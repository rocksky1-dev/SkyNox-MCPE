#include "ui/ClickGUI.hpp"
#include "ui/SkyNoxTheme.hpp"
#include "ui/VectorIcons.hpp"
#include "ui/HudEditor.hpp"
#include "ui/ImGuiRenderer.hpp"
#include "modules/ModuleManager.hpp"
#include "modules/hud/HudModule.hpp"
#include "core/ConfigManager.hpp"
#include "core/GameState.hpp"
#include "core/Logger.hpp"
#include "core/HookManager.hpp"
#include "core/PatternScanner.hpp"
#include "core/Bridge.hpp"
#include "graphics/PostFX/PostFxPasses.hpp"
#include "graphics/ShaderPipeline.hpp"

#include <android/keycodes.h>
#include <GLES3/gl3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <sstream>
#include <nlohmann/json.hpp>

namespace skynox::ui {
namespace {

using namespace theme;

int64_t nowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

const char* kSidebarNames[8] = {"All Modules", "Visual", "HUD", "Performance", "PvP", "Utility", "Profiles", "Settings"};
icons::Icon sidebarIcon(int i) {
    switch (i) {
        case 0: return icons::Icon::Grid;
        case 1: return icons::Icon::Eye;
        case 2: return icons::Icon::Layout;
        case 3: return icons::Icon::Bolt;
        case 4: return icons::Icon::Sword;
        case 5: return icons::Icon::Wrench;
        case 6: return icons::Icon::Layers;
        default: return icons::Icon::Gear;
    }
}

const char* kPanelTitles[6] = {"Profiles", "Client Settings", "Calculator & Portal Math", "Quick Notes", "Crash Log", "Favorite Servers"};

// Draws text clipped with an ellipsis when wider than maxWidth.
void textEllipsis(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, const std::string& text, ImU32 col, float maxWidth) {
    if (!font || text.empty() || maxWidth <= 4.0f) return;
    if (font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str()).x <= maxWidth) {
        dl->AddText(font, size, pos, col, text.c_str());
        return;
    }
    const char* ell = "...";
    float ellW = font->CalcTextSizeA(size, FLT_MAX, 0.0f, ell).x;
    size_t lo = 0, hi = text.size();
    while (lo < hi) {
        size_t mid = (lo + hi + 1) / 2;
        std::string sub = text.substr(0, mid);
        if (font->CalcTextSizeA(size, FLT_MAX, 0.0f, sub.c_str()).x + ellW <= maxWidth) lo = mid;
        else hi = mid - 1;
    }
    std::string cut = text.substr(0, lo);
    // Avoid cutting in the middle of a UTF-8 sequence.
    while (!cut.empty() && (static_cast<unsigned char>(cut.back()) & 0xC0) == 0x80) cut.pop_back();
    cut += ell;
    dl->AddText(font, size, pos, col, cut.c_str());
}

std::string lower(const std::string& s) {
    std::string out = s;
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

bool containsInsensitive(const std::string& haystack, const std::string& needle) {
    if (needle.empty()) return true;
    return lower(haystack).find(lower(needle)) != std::string::npos;
}

void wrapText(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, const std::string& text, ImU32 col, float maxWidth, int maxLines) {
    if (!font) return;
    size_t start = 0;
    float y = pos.y;
    int line = 0;
    const float lineH = size * 1.34f;
    while (start < text.size() && line < maxLines) {
        size_t end = text.size();
        // Find the longest prefix that fits; break on spaces when possible.
        size_t lo = start, hi = text.size();
        while (lo < hi) {
            size_t mid = (lo + hi + 1) / 2;
            std::string sub = text.substr(start, mid - start);
            if (font->CalcTextSizeA(size, FLT_MAX, 0.0f, sub.c_str()).x <= maxWidth) lo = mid;
            else hi = mid - 1;
        }
        end = lo;
        if (end < text.size()) {
            size_t sp = text.rfind(' ', end);
            if (sp != std::string::npos && sp > start + 2) end = sp;
        }
        if (end <= start) end = std::min(text.size(), start + 1);
        std::string lineText = text.substr(start, end - start);
        if (line == maxLines - 1 && end < text.size()) lineText += "...";
        dl->AddText(font, size, ImVec2(pos.x, y), col, lineText.c_str());
        y += lineH;
        start = end;
        while (start < text.size() && text[start] == ' ') ++start;
        ++line;
    }
}

// Small pill button: returns true when clicked. Used for the top bar and drawer actions.
bool pillButton(const char* label, ImVec2 size, bool active, bool accent = false, icons::Icon icon = icons::Icon::Grid, bool showIcon = false) {
    ImGui::PushID(label);
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton("##pill", size);
    bool hovered = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 a = p, b = ImVec2(p.x + size.x, p.y + size.y);
    float r = size.y * 0.5f;
    if (accent) {
        brandGradientRect(dl, a, b, r);
        if (hovered) dl->AddRectFilled(a, b, IM_COL32(255, 255, 255, 26), r);
    } else {
        dl->AddRectFilled(a, b, active ? IM_COL32(242, 72, 152, 52) : (hovered ? IM_COL32(42, 34, 62, 235) : IM_COL32(28, 23, 44, 225)), r);
        dl->AddRect(a, b, active ? Magenta : (hovered ? IM_COL32(255, 255, 255, 50) : Stroke), r, 0, 1.2f);
    }
    ImFont* f = fontBold ? fontBold : fontRegular;
    float fs = baseFontPx * 0.72f;
    ImVec2 ts(0, 0);
    float iconSize = fs * 1.05f;
    float gap = showIcon ? fs * 0.42f : 0.0f;
    if (f) ts = f->CalcTextSizeA(fs, FLT_MAX, 0.0f, label);
    float total = ts.x + (showIcon ? iconSize + gap : 0.0f);
    float x = a.x + (size.x - total) * 0.5f;
    float cy = a.y + size.y * 0.5f;
    ImU32 fg = active && !accent ? IM_COL32(255, 255, 255, 255) : (accent ? IM_COL32(255, 255, 255, 255) : TextSecondary);
    if (showIcon) {
        icons::draw(dl, icon, ImVec2(x + iconSize * 0.5f, cy), iconSize, fg, std::max(1.4f, fs * 0.09f));
        x += iconSize + gap;
    }
    if (f) dl->AddText(f, fs, ImVec2(x, cy - fs * 0.68f), fg, label);
    ImGui::PopID();
    return clicked;
}

// Gradient toggle switch. Returns true when clicked.
bool toggleSwitch(const char* id, bool value, float scale = 1.0f) {
    ImVec2 sz(52.0f * k * scale, 28.0f * k * scale);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(id, sz);
    bool clicked = ImGui::IsItemClicked();
    bool hovered = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 a = p, b = ImVec2(p.x + sz.x, p.y + sz.y);
    float r = sz.y * 0.5f;
    if (value) {
        brandGradientRect(dl, a, b, r);
    } else {
        dl->AddRectFilled(a, b, IM_COL32(38, 32, 56, 235), r);
        dl->AddRect(a, b, hovered ? IM_COL32(255, 255, 255, 70) : IM_COL32(255, 255, 255, 34), r, 0, 1.3f);
    }
    float kr = r - 3.5f * k * scale;
    float kx = value ? b.x - r : a.x + r;
    dl->AddCircleFilled(ImVec2(kx, a.y + r), kr, IM_COL32(0, 0, 0, 60), 20);
    dl->AddCircleFilled(ImVec2(kx, a.y + r - 1.0f), kr, IM_COL32(255, 255, 255, 255), 20);
    return clicked;
}

// Returns the ImGuiKey pressed this frame for keybind capture, or 0.
int capturePressedKey(int* outAndroidKey) {
    static const struct { ImGuiKey imgui; int android; } kMap[] = {
        {ImGuiKey_A, AKEYCODE_A}, {ImGuiKey_B, AKEYCODE_B}, {ImGuiKey_C, AKEYCODE_C}, {ImGuiKey_D, AKEYCODE_D},
        {ImGuiKey_E, AKEYCODE_E}, {ImGuiKey_F, AKEYCODE_F}, {ImGuiKey_G, AKEYCODE_G}, {ImGuiKey_H, AKEYCODE_H},
        {ImGuiKey_I, AKEYCODE_I}, {ImGuiKey_J, AKEYCODE_J}, {ImGuiKey_K, AKEYCODE_K}, {ImGuiKey_L, AKEYCODE_L},
        {ImGuiKey_M, AKEYCODE_M}, {ImGuiKey_N, AKEYCODE_N}, {ImGuiKey_O, AKEYCODE_O}, {ImGuiKey_P, AKEYCODE_P},
        {ImGuiKey_Q, AKEYCODE_Q}, {ImGuiKey_R, AKEYCODE_R}, {ImGuiKey_S, AKEYCODE_S}, {ImGuiKey_T, AKEYCODE_T},
        {ImGuiKey_U, AKEYCODE_U}, {ImGuiKey_V, AKEYCODE_V}, {ImGuiKey_W, AKEYCODE_W}, {ImGuiKey_X, AKEYCODE_X},
        {ImGuiKey_Y, AKEYCODE_Y}, {ImGuiKey_Z, AKEYCODE_Z},
        {ImGuiKey_0, AKEYCODE_0}, {ImGuiKey_1, AKEYCODE_1}, {ImGuiKey_2, AKEYCODE_2}, {ImGuiKey_3, AKEYCODE_3},
        {ImGuiKey_4, AKEYCODE_4}, {ImGuiKey_5, AKEYCODE_5}, {ImGuiKey_6, AKEYCODE_6}, {ImGuiKey_7, AKEYCODE_7},
        {ImGuiKey_8, AKEYCODE_8}, {ImGuiKey_9, AKEYCODE_9},
        {ImGuiKey_Space, AKEYCODE_SPACE}, {ImGuiKey_Tab, AKEYCODE_TAB}, {ImGuiKey_Enter, AKEYCODE_ENTER},
        {ImGuiKey_Backspace, AKEYCODE_DEL}, {ImGuiKey_LeftShift, AKEYCODE_SHIFT_LEFT}, {ImGuiKey_LeftCtrl, AKEYCODE_CTRL_LEFT},
        {ImGuiKey_LeftAlt, AKEYCODE_ALT_LEFT}, {ImGuiKey_UpArrow, AKEYCODE_DPAD_UP}, {ImGuiKey_DownArrow, AKEYCODE_DPAD_DOWN},
        {ImGuiKey_LeftArrow, AKEYCODE_DPAD_LEFT}, {ImGuiKey_RightArrow, AKEYCODE_DPAD_RIGHT},
        {ImGuiKey_Comma, AKEYCODE_COMMA}, {ImGuiKey_Period, AKEYCODE_PERIOD}, {ImGuiKey_Slash, AKEYCODE_SLASH},
        {ImGuiKey_Semicolon, AKEYCODE_SEMICOLON}, {ImGuiKey_Apostrophe, AKEYCODE_APOSTROPHE},
        {ImGuiKey_LeftBracket, AKEYCODE_LEFT_BRACKET}, {ImGuiKey_RightBracket, AKEYCODE_RIGHT_BRACKET},
        {ImGuiKey_Minus, AKEYCODE_MINUS}, {ImGuiKey_Equal, AKEYCODE_EQUALS}, {ImGuiKey_GraveAccent, AKEYCODE_GRAVE},
        {ImGuiKey_Backslash, AKEYCODE_BACKSLASH},
    };
    for (const auto& m : kMap) {
        if (ImGui::IsKeyPressed(m.imgui, false)) {
            if (outAndroidKey) *outAndroidKey = m.android;
            return static_cast<int>(m.imgui);
        }
    }
    return 0;
}

bool readFileAll(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

} // namespace

ClickGUI& ClickGUI::get() {
    static ClickGUI instance;
    return instance;
}

void ClickGUI::reset() {
    sidebar_ = SideAll;
    panel_ = -1;
    search_[0] = 0;
    enabledOnly_ = false;
    selected_ = nullptr;
    selectedSettingIndex_ = -1;
    bindingModule_ = nullptr;
    bindingTouch_ = false;
    g_rt.keybindCapture.store(false);
    pickerModule_ = nullptr;
    pickerSetting_.clear();
    calcOutput_.clear();
    calcPortal_.clear();
    calcHasResult_ = false;
    calcError_ = false;
    calcExpr_[0] = 0;
    notesBuf_[0] = 0;
    notesLoaded_ = false;
    crashText_.clear();
    crashLoaded_ = false;
    crashLoadedAt_ = 0;
    confirmDeleteIdx_ = -1;
}

void ClickGUI::setStatus(const std::string& msg, bool error) {
    statusMsg_ = msg;
    statusError_ = error;
    statusUntil_ = nowMs() + 2800;
}

bool ClickGUI::statusActive() {
    return !statusMsg_.empty() && nowMs() < statusUntil_;
}

void ClickGUI::requestPanel(int panelId) {
    panel_ = std::clamp(panelId, 0, 5);
    if (panel_ == 0) {
        // Refresh deletion confirmation etc.
        confirmDeleteIdx_ = -1;
    }
}

// ---- favorites --------------------------------------------------------------------------------
bool ClickGUI::isFavorite(const std::string& id) const {
    return std::find(favorites_.begin(), favorites_.end(), id) != favorites_.end();
}

void ClickGUI::loadFavorites() {
    if (favoritesLoaded_) return;
    favoritesLoaded_ = true;
    favorites_.clear();
    std::string path = ConfigManager::get().dir() + "/favorites.json";
    std::string text;
    if (!readFileAll(path, text)) return;
    try {
        nlohmann::json j = nlohmann::json::parse(text);
        if (j.is_array()) {
            for (const auto& v : j) if (v.is_string()) favorites_.push_back(v.get<std::string>());
        }
    } catch (...) {
        SX_LOGW("ClickGUI: favorites.json is corrupt, starting with an empty list");
    }
}

void ClickGUI::saveFavorites() const {
    std::string path = ConfigManager::get().dir() + "/favorites.json";
    nlohmann::json j = nlohmann::json::array();
    for (const auto& f : favorites_) j.push_back(f);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (out) out << j.dump(2);
}

void ClickGUI::toggleFavorite(const std::string& id) {
    loadFavorites();
    auto it = std::find(favorites_.begin(), favorites_.end(), id);
    if (it == favorites_.end()) favorites_.push_back(id);
    else favorites_.erase(it);
    saveFavorites();
}

// ---- sidebar ----------------------------------------------------------------------------------
void ClickGUI::drawSidebar(ImDrawList* dl, ImVec2 pos, ImVec2 size) {
    const float rowH = 50.0f * k;
    const float pad = 12.0f * k;
    // Brand header.
    float y = pos.y + 16.0f * k;
    ImVec2 logoC(pos.x + 34.0f * k, y + 22.0f * k);
    dl->AddCircleFilled(logoC, 21.0f * k, IM_COL32(34, 24, 54, 255), 28);
    dl->AddCircle(logoC, 21.0f * k, Magenta, 32, 2.0f * k);
    icons::draw(dl, icons::Icon::Logo, logoC, 24.0f * k, TextPrimary, 2.0f * k);
    gradientText(dl, fontBold ? fontBold : fontRegular, baseFontPx * 1.18f, ImVec2(pos.x + 64.0f * k, y + 2.0f * k), "SKYNOX",
                 Crimson, Purple, ImVec2(pos.x, pos.y), ImVec2(pos.x + size.x, pos.y + size.y));
    if (fontRegular) {
        dl->AddText(fontRegular, baseFontPx * 0.58f, ImVec2(pos.x + 66.0f * k, y + baseFontPx * 1.24f), TextMuted, "MCPE CLIENT");
    }
    y += 70.0f * k;
    dl->AddLine(ImVec2(pos.x + pad, y), ImVec2(pos.x + size.x - pad, y), Stroke, 1.0f);
    y += 10.0f * k;

    for (int i = 0; i < 8; ++i) {
        ImGui::PushID(i);
        ImVec2 rp(pos.x + pad * 0.6f, y);
        ImVec2 rs(size.x - pad * 1.2f, rowH - 4.0f * k);
        ImGui::SetCursorScreenPos(rp);
        bool clicked = ImGui::InvisibleButton("##nav", rs);
        bool hovered = ImGui::IsItemHovered();
        const bool sel = (i < 6) ? (sidebar_ == i && panel_ < 0) : (sidebar_ == i);
        ImVec2 a = rp, b = ImVec2(rp.x + rs.x, rp.y + rs.y);
        if (sel) {
            dl->AddRectFilled(a, b, IM_COL32(242, 72, 152, 38), 12.0f * k);
            dl->AddRect(a, b, alpha(Magenta, 0.75f), 12.0f * k, 0, 1.3f);
            dl->AddRectFilled(ImVec2(a.x + 1.0f, a.y + 10.0f * k), ImVec2(a.x + 4.5f * k, b.y - 10.0f * k), Magenta, 2.0f * k);
        } else if (hovered) {
            dl->AddRectFilled(a, b, IM_COL32(255, 255, 255, 10), 12.0f * k);
        }
        ImU32 fg = sel ? TextPrimary : (hovered ? TextPrimary : TextSecondary);
        icons::draw(dl, sidebarIcon(i), ImVec2(a.x + 28.0f * k, (a.y + b.y) * 0.5f), 22.0f * k, sel ? Magenta : fg, 2.0f * k);
        if (fontRegular) dl->AddText(fontRegular, baseFontPx * 0.80f, ImVec2(a.x + 52.0f * k, (a.y + b.y) * 0.5f - baseFontPx * 0.52f), fg, kSidebarNames[i]);
        if (i == 0) {
            // Count badge on "All Modules".
            const int count = static_cast<int>(ModuleManager::get().modules().size());
            char buf[16];
            snprintf(buf, sizeof(buf), "%d", count);
            if (fontBold) {
                float fs = baseFontPx * 0.6f;
                ImVec2 ts = fontBold->CalcTextSizeA(fs, FLT_MAX, 0.0f, buf);
                ImVec2 cb(b.x - 10.0f * k - ts.x - 12.0f * k, a.y + 9.0f * k);
                dl->AddRectFilled(cb, ImVec2(b.x - 10.0f * k, cb.y + fs + 8.0f * k), IM_COL32(255, 255, 255, 20), 10.0f * k);
                dl->AddText(fontBold, fs, ImVec2(cb.x + 6.0f * k, cb.y + 4.5f * k), TextSecondary, buf);
            }
        }
        if (clicked) {
            if (i < 6) {
                sidebar_ = i;
                panel_ = -1;
            } else if (i == 6) {
                sidebar_ = SideProfiles;
                panel_ = 0;
            } else {
                sidebar_ = SideSettings;
                panel_ = 1;
            }
        }
        ImGui::PopID();
        y += rowH;
    }

    // Footer: engine status + FPS.
    const float footY = pos.y + size.y - 92.0f * k;
    dl->AddLine(ImVec2(pos.x + pad, footY), ImVec2(pos.x + size.x - pad, footY), Stroke, 1.0f);
    const bool engine = g_game.engineHooked.load();
    ImU32 dot = engine ? Good : Warn;
    dl->AddCircleFilled(ImVec2(pos.x + 22.0f * k, footY + 22.0f * k), 4.5f * k, dot, 12);
    if (fontBold) {
        dl->AddText(fontBold, baseFontPx * 0.62f, ImVec2(pos.x + 34.0f * k, footY + 11.0f * k), TextPrimary,
                    engine ? "ENGINE HOOKED" : "ENGINE-GATED");
    }
    if (fontRegular) {
        char info[96];
        snprintf(info, sizeof(info), "Post-FX %s  |  %d FPS", ShaderPipeline::get().ready() ? "ready" : "idle", g_rt.fps.load());
        dl->AddText(fontRegular, baseFontPx * 0.58f, ImVec2(pos.x + 22.0f * k, footY + 36.0f * k), TextMuted, info);
        dl->AddText(fontRegular, baseFontPx * 0.58f, ImVec2(pos.x + 22.0f * k, footY + 52.0f * k), TextMuted, "v1.0.0  |  RockSky1");
    }
}

// ---- top bar ----------------------------------------------------------------------------------
void ClickGUI::drawTopBar(ImDrawList* dl, ImVec2 pos, ImVec2 size) {
    // Search field.
    const float searchW = std::min(360.0f * k, size.x * 0.42f);
    const float ctrlH = 46.0f * k;
    ImGui::SetCursorScreenPos(ImVec2(pos.x + 2.0f * k, pos.y + (size.y - ctrlH) * 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, ctrlH * 0.5f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(42.0f * k, (ctrlH - ImGui::GetFontSize()) * 0.5f));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(28 / 255.0f, 23 / 255.0f, 44 / 255.0f, 0.95f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(36 / 255.0f, 30 / 255.0f, 56 / 255.0f, 0.97f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(42 / 255.0f, 34 / 255.0f, 64 / 255.0f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(248 / 255.0f, 247 / 255.0f, 252 / 255.0f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, ImVec4(120 / 255.0f, 112 / 255.0f, 144 / 255.0f, 1.0f));
    ImGui::SetNextItemWidth(searchW);
    if (ImGui::InputTextWithHint("##search", "Search modules...", search_, sizeof(search_))) {
        // Typing always searches across all categories so results are never hidden by a stale filter.
    }
    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(2);
    icons::draw(dl, icons::Icon::Search, ImVec2(pos.x + 26.0f * k, pos.y + size.y * 0.5f), 20.0f * k, TextMuted, 2.0f * k);

    // Right-aligned controls: HUD Editor, Enabled Only, Close.
    float btnH = 42.0f * k;
    float closeW = 42.0f * k;
    float enW = 128.0f * k;
    float hudW = 128.0f * k;
    float gap = 10.0f * k;
    float x = pos.x + size.x - closeW;
    float y = pos.y + (size.y - btnH) * 0.5f;

    // Close (X)
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    ImGui::PushID("close_gui");
    bool closeClicked = ImGui::InvisibleButton("##close", ImVec2(closeW, btnH));
    bool closeHover = ImGui::IsItemHovered();
    dl->AddCircleFilled(ImVec2(x + closeW * 0.5f, y + btnH * 0.5f), btnH * 0.5f, closeHover ? IM_COL32(255, 96, 108, 220) : IM_COL32(34, 28, 54, 235), 24);
    icons::draw(dl, icons::Icon::Close, ImVec2(x + closeW * 0.5f, y + btnH * 0.5f), 18.0f * k, TextPrimary, 2.2f * k);
    ImGui::PopID();
    if (closeClicked) {
        g_rt.clickGuiOpen.store(false);
        return;
    }

    x -= gap + enW;
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (pillButton(enabledOnly_ ? "Enabled Only: ON" : "Enabled Only", ImVec2(enW, btnH), enabledOnly_)) {
        enabledOnly_ = !enabledOnly_;
    }

    x -= gap + hudW;
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (pillButton("HUD Editor", ImVec2(hudW, btnH), false, false, icons::Icon::Edit, true)) {
        g_rt.hudEditorOpen.store(true);
        g_rt.clickGuiOpen.store(false);
        panel_ = -1;
        selected_ = nullptr;
    }

    // Result count between search and buttons.
    dl->AddLine(ImVec2(pos.x, pos.y + size.y - 1.0f), ImVec2(pos.x + size.x, pos.y + size.y - 1.0f), Stroke, 1.0f);
}

// ---- module grid ------------------------------------------------------------------------------
void ClickGUI::drawModuleCard(ImDrawList* dl, Module* m, ImVec2 a, ImVec2 b, bool favorite) {
    ImGui::PushID(m->id().c_str());
    ImGui::SetCursorScreenPos(a);
    ImVec2 sz(b.x - a.x, b.y - a.y);
    bool clicked = ImGui::InvisibleButton("##card", sz);
    bool hovered = ImGui::IsItemHovered();
    const bool sel = (selected_ == m);
    theme::card(dl, a, b, 16.0f * k, sel, hovered, sel ? 1.0f : 0.0f);

    // Category icon tile.
    ImVec2 tileA(a.x + 14.0f * k, a.y + 16.0f * k);
    ImVec2 tileB(tileA.x + 44.0f * k, tileA.y + 44.0f * k);
    ImU32 tileCol = m->enabled ? alpha(Magenta, 0.22f) : IM_COL32(255, 255, 255, 14);
    dl->AddRectFilled(tileA, tileB, tileCol, 12.0f * k);
    dl->AddRect(tileA, tileB, m->enabled ? alpha(Magenta, 0.6f) : Stroke, 12.0f * k, 0, 1.0f);
    icons::draw(dl, icons::forCategory(static_cast<int>(m->category())), ImVec2((tileA.x + tileB.x) * 0.5f, (tileA.y + tileB.y) * 0.5f),
                24.0f * k, m->enabled ? TextPrimary : TextSecondary, 2.0f * k);

    // Toggle geometry (right side, vertically centred on the first line).
    const float togW = 52.0f * k, togH = 28.0f * k;
    ImVec2 togA(b.x - 14.0f * k - togW, a.y + 20.0f * k);

    // Name.
    ImFont* fb = fontBold ? fontBold : fontRegular;
    ImFont* fr = fontRegular ? fontRegular : fontBold;
    float nameSize = baseFontPx * 0.86f;
    float nameX = tileB.x + 12.0f * k;
    float nameMax = togA.x - 8.0f * k - nameX;
    float nameY = a.y + 15.0f * k;
    textEllipsis(dl, fb, nameSize, ImVec2(nameX, nameY), m->name(), TextPrimary, nameMax);

    // Engine badge next to the name when applicable (draw below the name if it does not fit).
    float tagY = nameY + nameSize * 1.12f;
    if (m->requiresEngine()) {
        const bool ready = ModuleManager::get().engineReady(m);
        const char* tag = ready ? "ENGINE OK" : "ENGINE";
        float fs = baseFontPx * 0.50f;
        ImVec2 ts = fb ? fb->CalcTextSizeA(fs, FLT_MAX, 0.0f, tag) : ImVec2(40, fs);
        ImVec2 ta(nameX, tagY);
        ImVec2 tb(ta.x + ts.x + 12.0f * k, ta.y + ts.y + 5.0f * k);
        dl->AddRectFilled(ta, tb, ready ? alpha(Good, 0.16f) : alpha(Warn, 0.14f), 6.0f * k);
        dl->AddText(fb, fs, ImVec2(ta.x + 6.0f * k, ta.y + 2.0f * k), ready ? Good : Warn, tag);
        tagY = tb.y + 3.0f * k;
    }

    // Description (up to 2 lines, clipped under the toggle column only on the first line).
    float descSize = baseFontPx * 0.66f;
    float descMaxW = b.x - 14.0f * k - nameX;
    if (m->requiresEngine()) {
        wrapText(dl, fr, descSize, ImVec2(nameX, tagY + 2.0f * k), m->description(), TextSecondary, descMaxW, 2);
    } else {
        wrapText(dl, fr, descSize, ImVec2(nameX, tagY + 2.0f * k), m->description(), TextSecondary, descMaxW, 2);
    }

    // Favorite star? Favorites are toggled from the drawer; draw a tiny dot marker here.
    if (favorite) {
        dl->AddCircleFilled(ImVec2(a.x + 12.0f * k, b.y - 12.0f * k), 3.5f * k, theme::Warn, 10);
    }

    // Gradient toggle.
    float r = togH * 0.5f;
    if (m->enabled) {
        brandGradientRect(dl, togA, ImVec2(togA.x + togW, togA.y + togH), r);
    } else {
        dl->AddRectFilled(togA, ImVec2(togA.x + togW, togA.y + togH), IM_COL32(40, 34, 58, 235), r);
        dl->AddRect(togA, ImVec2(togA.x + togW, togA.y + togH), hovered ? IM_COL32(255, 255, 255, 76) : IM_COL32(255, 255, 255, 36), r, 0, 1.3f);
    }
    float kr = r - 3.5f * k;
    float kx = m->enabled ? togA.x + togW - r : togA.x + r;
    dl->AddCircleFilled(ImVec2(kx, togA.y + r + 1.0f), kr, IM_COL32(0, 0, 0, 70), 20);
    dl->AddCircleFilled(ImVec2(kx, togA.y + r), kr, IM_COL32(255, 255, 255, 255), 20);

    if (clicked) {
        const ImVec2 mp = ImGui::GetIO().MousePos;
        const bool onToggle = mp.x >= togA.x - 8.0f * k && mp.y >= togA.y - 10.0f * k && mp.x <= togA.x + togW + 8.0f * k &&
                              mp.y <= togA.y + togH + 10.0f * k;
        if (onToggle) {
            auto& mm = ModuleManager::get();
            mm.setEnabled(m, !m->enabled);
            if (m->requiresEngine() && m->enabled && !mm.engineReady(m)) {
                // Still switch it on (the user may enable it before joining a world) but explain.
                setStatus(std::string(m->name()) + ": enabled - " + m->requirementLabel(), false);
            }
        } else {
            selected_ = (selected_ == m) ? nullptr : m;
            selectedSettingIndex_ = -1;
            pickerModule_ = nullptr;
        }
    }
    if (hovered && m->requiresEngine() && !ModuleManager::get().engineReady(m) && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        // Tooltip with the full requirement text for engine-gated modules.
        ImGui::SetTooltip("%s", m->requirementLabel());
    }
    ImGui::PopID();
}

void ClickGUI::drawGrid(ImDrawList* dl, ImVec2 pos, ImVec2 size) {
    auto& mm = ModuleManager::get();
    const std::string query = search_;
    const bool searching = !query.empty();

    std::vector<Module*> list;
    if (sidebar_ == SideAll) {
        for (const auto& up : mm.modules()) {
            Module* m = up.get();
            if (enabledOnly_ && !m->enabled) continue;
            if (searching && !containsInsensitive(m->name(), query) && !containsInsensitive(m->id(), query) &&
                !containsInsensitive(m->description(), query) && !containsInsensitive(categoryName(m->category()), query))
                continue;
            list.push_back(m);
        }
    } else {
        const int cat = sidebar_ - 1; // 0..4
        list = mm.modulesInCategory(cat);
        if (enabledOnly_ || searching) {
            std::vector<Module*> filtered;
            for (Module* m : list) {
                if (enabledOnly_ && !m->enabled) continue;
                if (searching && !containsInsensitive(m->name(), query) && !containsInsensitive(m->description(), query)) continue;
                filtered.push_back(m);
            }
            list.swap(filtered);
        }
    }

    ImGui::SetCursorScreenPos(pos);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::BeginChild("##grid_scroll", size, 0, ImGuiWindowFlags_NoBackground);
    ImDrawList* cdl = ImGui::GetWindowDrawList();
    ImVec2 origin = ImGui::GetCursorScreenPos();
    const float availW = size.x - 14.0f * k; // leave room for the scrollbar
    const float minCardW = 300.0f * k;
    const float gap = 12.0f * k;
    int cols = static_cast<int>(std::floor((availW + gap) / (minCardW + gap)));
    cols = std::clamp(cols, 1, 3);
    const float cardW = (availW - gap * static_cast<float>(cols - 1)) / static_cast<float>(cols);
    const float cardH = 116.0f * k;

    if (list.empty()) {
        ImVec2 c(origin.x + availW * 0.5f, origin.y + 80.0f * k);
        icons::draw(cdl, icons::Icon::Search, ImVec2(c.x, c.y), 40.0f * k, TextMuted, 3.0f * k);
        if (fontBold) {
            const char* msg = searching ? "No modules match your search" : (enabledOnly_ ? "No enabled modules here yet" : "No modules in this category");
            ImVec2 ts = fontBold->CalcTextSizeA(baseFontPx * 0.9f, FLT_MAX, 0.0f, msg);
            cdl->AddText(fontBold, baseFontPx * 0.9f, ImVec2(c.x - ts.x * 0.5f, c.y + 34.0f * k), TextSecondary, msg);
        }
    } else {
        // Reserve the scroll area, then place cards with manual cursor positions.
        const int rows = static_cast<int>((list.size() + cols - 1) / cols);
        float totalH = static_cast<float>(rows) * (cardH + gap) + 8.0f * k;
        ImGui::Dummy(ImVec2(availW, totalH));
        for (size_t i = 0; i < list.size(); ++i) {
            int r = static_cast<int>(i) / cols;
            int c = static_cast<int>(i) % cols;
            ImVec2 a(origin.x + static_cast<float>(c) * (cardW + gap), origin.y + static_cast<float>(r) * (cardH + gap));
            ImVec2 b(a.x + cardW, a.y + cardH);
            drawModuleCard(cdl, list[i], a, b, isFavorite(list[i]->id()));
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
}


namespace {

void hsvFromRgb(const Color4& c, float& h, float& s, float& v) {
    ImGui::ColorConvertRGBtoHSV(c.r, c.g, c.b, h, s, v);
}

Color4 rgbFromHsv(float h, float s, float v) {
    Color4 out;
    float r = 0, g = 0, b = 0;
    ImGui::ColorConvertHSVtoRGB(h, s, v, r, g, b);
    out.r = r;
    out.g = g;
    out.b = b;
    out.a = 1.0f;
    return out;
}

std::string colorToHex(const Color4& c) {
    char buf[16];
    snprintf(buf, sizeof(buf), "#%02X%02X%02X", static_cast<int>(std::clamp(c.r, 0.0f, 1.0f) * 255.0f + 0.5f),
             static_cast<int>(std::clamp(c.g, 0.0f, 1.0f) * 255.0f + 0.5f),
             static_cast<int>(std::clamp(c.b, 0.0f, 1.0f) * 255.0f + 0.5f));
    return buf;
}

bool parseHex(const char* text, Color4& out) {
    if (!text) return false;
    while (*text == ' ' || *text == '#') ++text;
    size_t len = strlen(text);
    while (len > 0 && (text[len - 1] == ' ' || text[len - 1] == '\n')) --len;
    if (len != 6 && len != 8) return false;
    char* end = nullptr;
    unsigned long v = strtoul(text, &end, 16);
    if (end != text + len) return false;
    if (len == 6) {
        out.r = static_cast<float>((v >> 16) & 0xFF) / 255.0f;
        out.g = static_cast<float>((v >> 8) & 0xFF) / 255.0f;
        out.b = static_cast<float>(v & 0xFF) / 255.0f;
        out.a = 1.0f;
    } else {
        out.r = static_cast<float>((v >> 24) & 0xFF) / 255.0f;
        out.g = static_cast<float>((v >> 16) & 0xFF) / 255.0f;
        out.b = static_cast<float>((v >> 8) & 0xFF) / 255.0f;
        out.a = static_cast<float>(v & 0xFF) / 255.0f;
    }
    return true;
}

float sliderHeight() {
    return 38.0f * theme::k;
}

} // namespace

void ClickGUI::drawDrawer(ImDrawList* dl, ImVec2 pos, ImVec2 size) {
    Module* m = selected_;
    if (!m) return;
    // Validate that the selected module still exists in the registry.
    bool exists = false;
    for (const auto& up : ModuleManager::get().modules()) {
        if (up.get() == m) { exists = true; break; }
    }
    if (!exists) {
        selected_ = nullptr;
        return;
    }

    ImVec2 a = pos, b = ImVec2(pos.x + size.x, pos.y + size.y);
    dl->AddRectFilled(ImVec2(a.x + 2, a.y + 5), ImVec2(b.x + 2, b.y + 5), IM_COL32(0, 0, 0, 80), 18.0f * k);
    dl->AddRectFilled(a, b, IM_COL32(21, 18, 33, 246), 18.0f * k);
    theme::brandGradientOutline(dl, a, b, 18.0f * k, 1.4f);

    const float pad = 18.0f * k;
    const float headerH = 74.0f * k;

    // Header: icon tile, name, category, close.
    ImVec2 tileA(a.x + pad, a.y + 16.0f * k);
    ImVec2 tileB(tileA.x + 42.0f * k, tileA.y + 42.0f * k);
    dl->AddRectFilled(tileA, tileB, alpha(Magenta, 0.20f), 12.0f * k);
    icons::draw(dl, icons::forCategory(static_cast<int>(m->category())),
                ImVec2((tileA.x + tileB.x) * 0.5f, (tileA.y + tileB.y) * 0.5f), 22.0f * k, TextPrimary, 2.0f * k);
    ImFont* fb = fontBold ? fontBold : fontRegular;
    ImFont* fr = fontRegular ? fontRegular : fontBold;
    float nameSize = baseFontPx * 0.98f;
    float nameX = tileB.x + 12.0f * k;
    float nameMax = b.x - pad - 48.0f * k - nameX;
    textEllipsis(dl, fb, nameSize, ImVec2(nameX, a.y + 16.0f * k), m->name(), TextPrimary, nameMax);
    if (fr) {
        dl->AddText(fr, baseFontPx * 0.60f, ImVec2(nameX, a.y + 18.0f * k + nameSize * 1.08f), TextMuted, categoryName(m->category()));
    }
    // Close button.
    ImGui::SetCursorScreenPos(ImVec2(b.x - pad - 34.0f * k, a.y + 16.0f * k));
    ImGui::PushID("drawer_close");
    bool closeClicked = ImGui::InvisibleButton("##x", ImVec2(34.0f * k, 34.0f * k));
    bool closeHover = ImGui::IsItemHovered();
    dl->AddCircleFilled(ImVec2(b.x - pad - 17.0f * k, a.y + 33.0f * k), 17.0f * k,
                        closeHover ? IM_COL32(255, 96, 108, 200) : IM_COL32(255, 255, 255, 16), 22);
    icons::draw(dl, icons::Icon::Close, ImVec2(b.x - pad - 17.0f * k, a.y + 33.0f * k), 14.0f * k, TextPrimary, 1.8f * k);
    ImGui::PopID();
    if (closeClicked) {
        selected_ = nullptr;
        bindingModule_ = nullptr;
        g_rt.keybindCapture.store(false);
        pickerModule_ = nullptr;
        return;
    }
    dl->AddLine(ImVec2(a.x + pad, a.y + headerH), ImVec2(b.x - pad, a.y + headerH), Stroke, 1.0f);

    // Scrollable body.
    ImVec2 bodyPos(a.x + pad, a.y + headerH + 10.0f * k);
    ImVec2 bodySize(size.x - pad * 2.0f, size.y - headerH - 20.0f * k);
    ImGui::SetCursorScreenPos(bodyPos);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::BeginChild("##drawer_body", bodySize, 0, ImGuiWindowFlags_NoBackground);
    const float W = bodySize.x - 8.0f * k;

    // Description.
    if (fr && fontBold) {
        ImDrawList* ddl = ImGui::GetWindowDrawList();
        ImVec2 p = ImGui::GetCursorScreenPos();
        // Measure wrapped height first.
        int lines = 1;
        {
            float acc = 0.0f;
            std::string word;
            for (size_t i = 0; i <= m->description().size(); ++i) {
                char ch = i < m->description().size() ? m->description()[i] : ' ';
                if (ch == ' ') {
                    std::string test = word + " ";
                    float w = fr->CalcTextSizeA(baseFontPx * 0.68f, FLT_MAX, 0.0f, test.c_str()).x;
                    if (acc + w > W && acc > 0.0f) {
                        ++lines;
                        acc = w;
                    } else {
                        acc += w;
                    }
                    word.clear();
                } else {
                    word.push_back(ch);
                }
            }
        }
        float descH = static_cast<float>(lines) * baseFontPx * 0.68f * 1.36f + 4.0f * k;
        wrapText(ddl, fr, baseFontPx * 0.68f, p, m->description(), TextSecondary, W, lines + 1);
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + descH));
    }

    // Engine-gated warning.
    if (m->requiresEngine() && !ModuleManager::get().engineReady(m)) {
        ImDrawList* ddl = ImGui::GetWindowDrawList();
        ImVec2 p = ImGui::GetCursorScreenPos();
        float h = 64.0f * k;
        ddl->AddRectFilled(p, ImVec2(p.x + W, p.y + h), alpha(Warn, 0.10f), 10.0f * k);
        ddl->AddRect(p, ImVec2(p.x + W, p.y + h), alpha(Warn, 0.45f), 10.0f * k, 0, 1.2f);
        icons::draw(ddl, icons::Icon::Shield, ImVec2(p.x + 22.0f * k, p.y + h * 0.5f), 20.0f * k, Warn, 2.0f * k);
        if (fb) ddl->AddText(fb, baseFontPx * 0.62f, ImVec2(p.x + 42.0f * k, p.y + 9.0f * k), Warn, "Engine-gated module");
        if (fr) wrapText(ddl, fr, baseFontPx * 0.58f, ImVec2(p.x + 42.0f * k, p.y + 30.0f * k), m->requirementLabel(), TextSecondary, W - 52.0f * k, 2);
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + h + 10.0f * k));
    }

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f * k, 8.0f * k));

    // Enable row.
    {
        ImDrawList* ddl = ImGui::GetWindowDrawList();
        ImVec2 p = ImGui::GetCursorScreenPos();
        float rowH = 46.0f * k;
        ddl->AddRectFilled(p, ImVec2(p.x + W, p.y + rowH), IM_COL32(255, 255, 255, 8), 12.0f * k);
        if (fb) ddl->AddText(fb, baseFontPx * 0.74f, ImVec2(p.x + 14.0f * k, p.y + (rowH - baseFontPx * 0.74f) * 0.5f - 1.0f * k), TextPrimary, "Enabled");
        ImGui::SetCursorScreenPos(ImVec2(p.x + W - 62.0f * k, p.y + (rowH - 28.0f * k) * 0.5f));
        if (toggleSwitch("##drawer_enable", m->enabled)) {
            ModuleManager::get().setEnabled(m, !m->enabled);
        }
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + rowH + 8.0f * k));
    }

    // Settings.
    if (m->settings.empty()) {
        if (fr) {
            ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddText(fr, baseFontPx * 0.66f, p, TextMuted, "This module has no adjustable settings.");
            ImGui::Dummy(ImVec2(W, baseFontPx));
        }
    } else {
        if (fb) {
            ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddText(fb, baseFontPx * 0.6f, p, TextMuted, "SETTINGS");
            ImGui::Dummy(ImVec2(W, baseFontPx * 0.6f + 2.0f * k));
        }
        for (size_t i = 0; i < m->settings.size(); ++i) {
            Setting& s = m->settings[i];
            ImGui::PushID(static_cast<int>(i) * 131 + 7);
            drawSettingWidget(m, s, W);
            ImGui::PopID();
        }
    }

    // Color picker is drawn after the settings list in the same scroll region.
    if (pickerModule_ == m && !pickerSetting_.empty()) {
        Setting* ps = m->findSetting(pickerSetting_);
        if (ps && ps->type == SettingType::Color) {
            drawColorPicker(m, *ps, W);
        } else {
            pickerModule_ = nullptr;
            pickerSetting_.clear();
        }
    }

    // Divider.
    {
        ImVec2 p = ImGui::GetCursorScreenPos();
        float gap = 10.0f * k;
        ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x, p.y + gap * 0.5f), ImVec2(p.x + W, p.y + gap * 0.5f), Stroke, 1.0f);
        ImGui::Dummy(ImVec2(W, gap));
    }

    // Keybind binder.
    {
        ImVec2 p = ImGui::GetCursorScreenPos();
        float rowH = 42.0f * k;
        if (fb) {
            ImGui::GetWindowDrawList()->AddText(fb, baseFontPx * 0.7f, ImVec2(p.x + 2.0f * k, p.y + (rowH - baseFontPx * 0.7f) * 0.5f), TextPrimary, "Keybind");
        }
        const bool capturing = bindingModule_ == m && !bindingTouch_;
        char label[64];
        if (capturing) snprintf(label, sizeof(label), "Press a key...");
        else if (m->keybindEnabled && m->keyCode != 0) snprintf(label, sizeof(label), "%s", ImGuiRenderer::keyName(m->keyCode).c_str());
        else snprintf(label, sizeof(label), "Unbound");
        ImGui::SetCursorScreenPos(ImVec2(p.x + W - 176.0f * k, p.y + 2.0f * k));
        if (pillButton(label, ImVec2(120.0f * k, rowH - 4.0f * k), capturing, false, icons::Icon::Key, true)) {
            if (capturing) {
                bindingModule_ = nullptr;
                g_rt.keybindCapture.store(false);
            } else {
                bindingModule_ = m;
                bindingTouch_ = false;
                g_rt.keybindCapture.store(true);
            }
        }
        ImGui::SetCursorScreenPos(ImVec2(p.x + W - 50.0f * k, p.y + 2.0f * k));
        if (pillButton("Clear", ImVec2(50.0f * k, rowH - 4.0f * k), false)) {
            m->keybindEnabled = false;
            m->keyCode = 0;
            bindingModule_ = nullptr;
            g_rt.keybindCapture.store(false);
            ModuleManager::get().saveActive();
        }
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + rowH));
    }

    // Touch button toggle.
    {
        ImVec2 p = ImGui::GetCursorScreenPos();
        float rowH = 44.0f * k;
        if (fb) {
            ImGui::GetWindowDrawList()->AddText(fb, baseFontPx * 0.7f, ImVec2(p.x + 2.0f * k, p.y + 6.0f * k), TextPrimary, "Show Quick Touch Button");
        }
        if (fr) {
            ImGui::GetWindowDrawList()->AddText(fr, baseFontPx * 0.56f, ImVec2(p.x + 2.0f * k, p.y + 6.0f * k + baseFontPx * 0.86f), TextMuted,
                                                "Circular button on the right edge while in game");
        }
        ImGui::SetCursorScreenPos(ImVec2(p.x + W - 62.0f * k, p.y + (rowH - 28.0f * k) * 0.5f));
        if (toggleSwitch("##touchbtn", m->touchButton)) {
            m->touchButton = !m->touchButton;
            ModuleManager::get().saveActive();
        }
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + rowH));
    }

    // Action buttons: Favorite, Reset, Action.
    {
        ImVec2 p = ImGui::GetCursorScreenPos();
        float rowH = 44.0f * k;
        float gap = 8.0f * k;
        const bool fav = isFavorite(m->id());
        float wFav = 118.0f * k;
        bool showAction = m->hasAction();
        float wAction = showAction ? 128.0f * k : 0.0f;
        float wReset = W - wFav - (showAction ? wAction + gap : 0.0f) - gap;
        ImGui::SetCursorScreenPos(p);
        if (pillButton(fav ? "Favorited" : "Favorite", ImVec2(wFav, rowH), fav, false, icons::Icon::Shield, true)) {
            toggleFavorite(m->id());
        }
        ImGui::SetCursorScreenPos(ImVec2(p.x + wFav + gap, p.y));
        if (pillButton("Reset Defaults", ImVec2(wReset, rowH), false, false, icons::Icon::Reset, true)) {
            m->resetDefaults();
            m->onSettingChanged("*");
            pickerModule_ = nullptr;
            ModuleManager::get().saveActive();
            setStatus("Settings reset to defaults");
        }
        if (showAction) {
            ImGui::SetCursorScreenPos(ImVec2(p.x + W - wAction, p.y));
            if (pillButton("Run Action", ImVec2(wAction, rowH), false, true, icons::Icon::Play, true)) {
                m->onAction();
                ModuleManager::get().saveActive();
            }
        }
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + rowH + 6.0f * k));
    }

    if (statusActive()) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        if (fr) {
            ImGui::GetWindowDrawList()->AddText(fr, baseFontPx * 0.62f, ImVec2(p.x + 2.0f * k, p.y), statusError_ ? Bad : Good, statusMsg_.c_str());
        }
        ImGui::Dummy(ImVec2(W, baseFontPx));
    }
    ImGui::Dummy(ImVec2(W, 12.0f * k));

    ImGui::PopStyleVar();
    ImGui::EndChild();
    ImGui::PopStyleColor();
}

void ClickGUI::drawSettingWidget(Module* m, Setting& s, float width) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* fr = fontRegular ? fontRegular : fontBold;
    ImFont* fb = fontBold ? fontBold : fontRegular;
    if (!fr) return;
    ImVec2 p = ImGui::GetCursorScreenPos();
    const float labelSize = baseFontPx * 0.70f;

    switch (s.type) {
        case SettingType::Bool: {
            float rowH = 44.0f * k;
            dl->AddRectFilled(p, ImVec2(p.x + width, p.y + rowH), IM_COL32(255, 255, 255, 7), 10.0f * k);
            textEllipsis(dl, fr, labelSize, ImVec2(p.x + 12.0f * k, p.y + (rowH - labelSize) * 0.5f - 1.0f * k), s.label, TextPrimary,
                         width - 82.0f * k);
            ImGui::SetCursorScreenPos(ImVec2(p.x + width - 62.0f * k, p.y + (rowH - 28.0f * k) * 0.5f));
            if (toggleSwitch("##bool", s.b)) {
                s.b = !s.b;
                m->onSettingChanged(s.id);
                ModuleManager::get().saveActive();
            }
            ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + rowH + 8.0f * k));
            if (!s.help.empty()) {
                dl->AddText(fr, baseFontPx * 0.54f, ImVec2(p.x + 12.0f * k, p.y + rowH + 2.0f * k), TextMuted, s.help.c_str());
                ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + rowH + 8.0f * k + baseFontPx * 0.64f));
            }
            break;
        }
        case SettingType::Int: {
            char label[160];
            snprintf(label, sizeof(label), "%s  [%d%s]", s.label.c_str(), s.i, s.unit.c_str());
            dl->AddText(fr, labelSize, p, TextPrimary, label);
            ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + labelSize * 1.12f + 2.0f * k));
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(12.0f * k, 7.0f * k));
            ImGui::SetNextItemWidth(width);
            int v = s.i;
            bool changed = ImGui::SliderInt("##int", &v, static_cast<int>(s.minVal), static_cast<int>(s.maxVal), "%d");
            if (changed) {
                s.i = std::clamp(v, static_cast<int>(s.minVal), static_cast<int>(s.maxVal));
                m->onSettingChanged(s.id);
            }
            if (ImGui::IsItemDeactivatedAfterEdit()) ModuleManager::get().saveActive();
            ImGui::PopStyleVar();
            ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + labelSize * 1.12f + 2.0f * k + sliderHeight() + 1.0f * k));
            if (!s.help.empty()) {
                dl->AddText(fr, baseFontPx * 0.54f, ImGui::GetCursorScreenPos(), TextMuted, s.help.c_str());
                ImGui::Dummy(ImVec2(width, baseFontPx * 0.64f));
            }
            break;
        }
        case SettingType::Float: {
            char label[160];
            char num[32];
            snprintf(num, sizeof(num), (s.step >= 1.0f || std::fabs(s.maxVal - s.minVal) >= 20.0f) ? "%.0f%s%s" : "%.2f%s%s", s.f, s.unit.empty() ? "" : " ", s.unit.c_str());
            snprintf(label, sizeof(label), "%s  [%s]", s.label.c_str(), num);
            dl->AddText(fr, labelSize, p, TextPrimary, label);
            ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + labelSize * 1.12f + 2.0f * k));
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(12.0f * k, 7.0f * k));
            ImGui::SetNextItemWidth(width);
            float v = s.f;
            bool changed = ImGui::SliderFloat("##float", &v, s.minVal, s.maxVal, num);
            if (changed) {
                if (s.step > 0.0f) v = roundf(v / s.step) * s.step;
                s.f = std::clamp(v, s.minVal, s.maxVal);
                m->onSettingChanged(s.id);
            }
            if (ImGui::IsItemDeactivatedAfterEdit()) ModuleManager::get().saveActive();
            ImGui::PopStyleVar();
            ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + labelSize * 1.12f + 2.0f * k + sliderHeight() + 1.0f * k));
            if (!s.help.empty()) {
                dl->AddText(fr, baseFontPx * 0.54f, ImGui::GetCursorScreenPos(), TextMuted, s.help.c_str());
                ImGui::Dummy(ImVec2(width, baseFontPx * 0.64f));
            }
            break;
        }
        case SettingType::Enum: {
            dl->AddText(fr, labelSize, p, TextPrimary, s.label.c_str());
            ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + labelSize * 1.12f + 2.0f * k));
            const int n = static_cast<int>(s.options.size());
            const float gap = 6.0f * k;
            const float pillH = 36.0f * k;
            float x = 0.0f;
            float y = 0.0f;
            for (int i = 0; i < n; ++i) {
                const std::string& opt = s.options[i];
                float tw = fb ? fb->CalcTextSizeA(baseFontPx * 0.66f, FLT_MAX, 0.0f, opt.c_str()).x : baseFontPx * 2.0f;
                float pw = std::min(tw + 26.0f * k, width);
                if (x > 0.0f && x + pw > width) {
                    x = 0.0f;
                    y += pillH + gap;
                }
                ImGui::SetCursorScreenPos(ImVec2(p.x + x, p.y + labelSize * 1.12f + 2.0f * k + y));
                const bool active = s.i == i;
                ImGui::PushID(i * 17 + 3);
                ImVec2 bp = ImGui::GetCursorScreenPos();
                bool clicked = ImGui::InvisibleButton("##enumopt", ImVec2(pw, pillH));
                bool hov = ImGui::IsItemHovered();
                ImDrawList* edl = ImGui::GetWindowDrawList();
                float r = pillH * 0.5f;
                if (active) {
                    brandGradientRect(edl, bp, ImVec2(bp.x + pw, bp.y + pillH), r);
                } else {
                    edl->AddRectFilled(bp, ImVec2(bp.x + pw, bp.y + pillH), hov ? IM_COL32(44, 36, 66, 240) : IM_COL32(30, 25, 46, 235), r);
                    edl->AddRect(bp, ImVec2(bp.x + pw, bp.y + pillH), Stroke, r, 0, 1.1f);
                }
                ImVec2 ts = fb ? fb->CalcTextSizeA(baseFontPx * 0.66f, FLT_MAX, 0.0f, opt.c_str()) : ImVec2(tw, baseFontPx * 0.66f);
                edl->AddText(fb, baseFontPx * 0.66f, ImVec2(bp.x + (pw - ts.x) * 0.5f, bp.y + (pillH - ts.y) * 0.5f),
                             active ? IM_COL32(255, 255, 255, 255) : TextSecondary, opt.c_str());
                ImGui::PopID();
                if (clicked && s.i != i) {
                    s.i = i;
                    m->onSettingChanged(s.id);
                    ModuleManager::get().saveActive();
                }
                x += pw + gap;
            }
            float totalH = y + pillH;
            ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + labelSize * 1.12f + 2.0f * k + totalH + 8.0f * k));
            if (!s.help.empty()) {
                dl->AddText(fr, baseFontPx * 0.54f, ImGui::GetCursorScreenPos(), TextMuted, s.help.c_str());
                ImGui::Dummy(ImVec2(width, baseFontPx * 0.64f));
            }
            break;
        }
        case SettingType::String: {
            dl->AddText(fr, labelSize, p, TextPrimary, s.label.c_str());
            ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + labelSize * 1.12f + 2.0f * k));
            char buf[256];
            snprintf(buf, sizeof(buf), "%s", s.s.substr(0, 255).c_str());
            ImGui::SetNextItemWidth(width);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(12.0f * k, 7.0f * k));
            if (ImGui::InputText("##str", buf, sizeof(buf))) {
                s.s = buf;
                m->onSettingChanged(s.id);
            }
            if (ImGui::IsItemDeactivatedAfterEdit()) ModuleManager::get().saveActive();
            ImGui::PopStyleVar();
            ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + labelSize * 1.12f + 2.0f * k + sliderHeight() + 7.0f * k));
            break;
        }
        case SettingType::Color: {
            float rowH = 42.0f * k;
            dl->AddRectFilled(p, ImVec2(p.x + width, p.y + rowH), IM_COL32(255, 255, 255, 7), 10.0f * k);
            textEllipsis(dl, fr, labelSize, ImVec2(p.x + 12.0f * k, p.y + (rowH - labelSize) * 0.5f - 1.0f * k), s.label, TextPrimary,
                         width - 178.0f * k);
            const bool open = pickerModule_ == m && pickerSetting_ == s.id;
            ImVec2 swA(p.x + width - 166.0f * k, p.y + 7.0f * k);
            ImVec2 swB(swA.x + 44.0f * k, p.y + rowH - 7.0f * k);
            ImGui::SetCursorScreenPos(swA);
            ImGui::PushID("swatch");
            bool swClicked = ImGui::InvisibleButton("##sw", ImVec2(swB.x - swA.x, swB.y - swA.y));
            bool swHover = ImGui::IsItemHovered();
            ImDrawList* sdl = ImGui::GetWindowDrawList();
            ImU32 c = IM_COL32(static_cast<int>(s.color.r * 255), static_cast<int>(s.color.g * 255), static_cast<int>(s.color.b * 255), 255);
            sdl->AddRectFilled(swA, swB, c, 8.0f * k);
            sdl->AddRect(swA, swB, open ? Magenta : (swHover ? IM_COL32(255, 255, 255, 110) : IM_COL32(255, 255, 255, 50)), 8.0f * k, 0, open ? 2.0f : 1.2f);
            ImGui::PopID();
            if (swClicked) {
                if (open) {
                    pickerModule_ = nullptr;
                    pickerSetting_.clear();
                } else {
                    pickerModule_ = m;
                    pickerSetting_ = s.id;
                    hsvFromRgb(s.color, pickerHsv_[0], pickerHsv_[1], pickerHsv_[2]);
                }
            }
            // Hex label + Chroma flag.
            if (fb) {
                std::string hex = colorToHex(s.color);
                sdl->AddText(fb, baseFontPx * 0.62f, ImVec2(swB.x + 10.0f * k, p.y + 9.0f * k), TextPrimary, hex.c_str());
            }
            if (fr) {
                sdl->AddText(fr, baseFontPx * 0.52f, ImVec2(swB.x + 10.0f * k, p.y + 9.0f * k + baseFontPx * 0.74f),
                             s.chroma ? Magenta : TextMuted, s.chroma ? "Chroma ON" : "Solid");
            }
            ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + rowH + 8.0f * k));
            if (open) drawColorPicker(m, s, width);
            break;
        }
    }
}

void ClickGUI::drawColorPicker(Module* m, Setting& s, float width) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* fr = fontRegular ? fontRegular : fontBold;
    ImVec2 p = ImGui::GetCursorScreenPos();
    const float side = std::min(width - 4.0f * k, 230.0f * k);
    const float hueH = 24.0f * k;
    const float pad = 12.0f * k;
    const float totalH = side + hueH + 74.0f * k + pad * 2.0f;

    dl->AddRectFilled(p, ImVec2(p.x + width, p.y + totalH), IM_COL32(15, 13, 24, 235), 14.0f * k);
    dl->AddRect(p, ImVec2(p.x + width, p.y + totalH), Stroke, 14.0f * k, 0, 1.2f);

    ImVec2 sqA(p.x + pad, p.y + pad);
    ImVec2 sqB(sqA.x + side, sqA.y + side);
    const float hue = pickerHsv_[0];

    // Saturation/Value square: base hue, white gradient left->right, black gradient top->bottom.
    Color4 pure = rgbFromHsv(hue, 1.0f, 1.0f);
    ImU32 pureCol = IM_COL32(static_cast<int>(pure.r * 255), static_cast<int>(pure.g * 255), static_cast<int>(pure.b * 255), 255);
    dl->AddRectFilled(sqA, sqB, pureCol, 0.0f);
    dl->AddRectFilledMultiColor(sqA, sqB, IM_COL32(255, 255, 255, 255), IM_COL32(255, 255, 255, 0), IM_COL32(255, 255, 255, 0), IM_COL32(255, 255, 255, 255));
    dl->AddRectFilledMultiColor(sqA, sqB, IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 255), IM_COL32(0, 0, 0, 255));

    ImGui::SetCursorScreenPos(sqA);
    ImGui::PushID("sv_square");
    ImGui::InvisibleButton("##sv", ImVec2(side, side));
    bool svChanged = false;
    if (ImGui::IsItemActive()) {
        ImVec2 mp = ImGui::GetIO().MousePos;
        pickerHsv_[1] = std::clamp((mp.x - sqA.x) / side, 0.0f, 1.0f);
        pickerHsv_[2] = std::clamp(1.0f - (mp.y - sqA.y) / side, 0.0f, 1.0f);
        svChanged = true;
    }
    ImGui::PopID();
    // Cursor ring.
    {
        float cx = sqA.x + pickerHsv_[1] * side;
        float cy = sqA.y + (1.0f - pickerHsv_[2]) * side;
        dl->AddCircle(ImVec2(cx, cy), 9.0f * k, IM_COL32(0, 0, 0, 200), 20, 3.5f * k);
        dl->AddCircle(ImVec2(cx, cy), 9.0f * k, IM_COL32(255, 255, 255, 255), 20, 1.8f * k);
    }

    // Hue bar.
    ImVec2 hA(sqA.x, sqB.y + 12.0f * k);
    ImVec2 hB(hA.x + side, hA.y + hueH);
    const int bands = 6;
    ImU32 hueCols[7];
    for (int i = 0; i <= bands; ++i) {
        Color4 c = rgbFromHsv(static_cast<float>(i) / static_cast<float>(bands), 1.0f, 1.0f);
        hueCols[i] = IM_COL32(static_cast<int>(c.r * 255), static_cast<int>(c.g * 255), static_cast<int>(c.b * 255), 255);
    }
    float bh = (hB.x - hA.x) / static_cast<float>(bands);
    for (int i = 0; i < bands; ++i) {
        dl->AddRectFilledMultiColor(ImVec2(hA.x + i * bh, hA.y), ImVec2(hA.x + (i + 1) * bh + 1.0f, hA.y + hueH), hueCols[i], hueCols[i + 1], hueCols[i + 1], hueCols[i]);
    }
    dl->AddRect(hA, hB, IM_COL32(255, 255, 255, 40), 6.0f * k, 0, 1.0f);
    ImGui::SetCursorScreenPos(hA);
    ImGui::PushID("hue_bar");
    ImGui::InvisibleButton("##hue", ImVec2(side, hueH));
    bool hueChanged = false;
    if (ImGui::IsItemActive()) {
        pickerHsv_[0] = std::clamp((ImGui::GetIO().MousePos.x - hA.x) / side, 0.0f, 0.9999f);
        hueChanged = true;
    }
    ImGui::PopID();
    {
        float hx = hA.x + pickerHsv_[0] * side;
        dl->AddRectFilled(ImVec2(hx - 4.0f * k, hA.y - 3.0f * k), ImVec2(hx + 4.0f * k, hB.y + 3.0f * k), IM_COL32(255, 255, 255, 255), 4.0f * k);
        dl->AddRect(ImVec2(hx - 4.0f * k, hA.y - 3.0f * k), ImVec2(hx + 4.0f * k, hB.y + 3.0f * k), IM_COL32(0, 0, 0, 160), 4.0f * k, 0, 1.0f);
    }

    if (svChanged || hueChanged) {
        float alpha = s.color.a;
        s.color = rgbFromHsv(pickerHsv_[0], pickerHsv_[1], pickerHsv_[2]);
        s.color.a = alpha;
        m->onSettingChanged(s.id);
    }
    if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) && (svChanged || hueChanged)) {
        ModuleManager::get().saveActive();
    }

    // Hex input + Chroma toggle row.
    float rowY = hB.y + 14.0f * k;
    char hexBuf[16];
    snprintf(hexBuf, sizeof(hexBuf), "%s", colorToHex(s.color).c_str());
    ImGui::SetCursorScreenPos(ImVec2(sqA.x, rowY));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f * k, 6.0f * k));
    ImGui::SetNextItemWidth(side * 0.44f);
    ImGui::PushID("hex_input");
    bool hexCommitted = ImGui::InputText("##hex", hexBuf, sizeof(hexBuf), ImGuiInputTextFlags_CharsUppercase | ImGuiInputTextFlags_EnterReturnsTrue);
    bool hexDeactivated = ImGui::IsItemDeactivatedAfterEdit();
    ImGui::PopID();
    ImGui::PopStyleVar();
    if (hexCommitted || hexDeactivated) {
        Color4 parsed;
        if (parseHex(hexBuf, parsed)) {
            parsed.a = s.color.a;
            s.color = parsed;
            hsvFromRgb(s.color, pickerHsv_[0], pickerHsv_[1], pickerHsv_[2]);
            m->onSettingChanged(s.id);
            ModuleManager::get().saveActive();
        } else {
            setStatus("Hex colour must be #RRGGBB or #RRGGBBAA", true);
        }
    }
    // Chroma toggle (own row keeps touch targets large).
    float chromaY = rowY + 42.0f * k;
    if (fr) {
        dl->AddText(fr, baseFontPx * 0.68f, ImVec2(sqA.x, chromaY + 4.0f * k), TextPrimary, "Chroma (animated hue cycle)");
    }
    ImGui::SetCursorScreenPos(ImVec2(sqA.x + side - 54.0f * k, chromaY));
    if (toggleSwitch("##chroma", s.chroma, 0.92f)) {
        s.chroma = !s.chroma;
        ModuleManager::get().saveActive();
    }

    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + totalH + 10.0f * k));
}


namespace {

// ---- expression evaluator -------------------------------------------------------------------
struct ExprParser {
    const char* s;
    bool ok = true;
    const char* err = "";

    void ws() {
        while (*s == ' ' || *s == '\t') ++s;
    }
    bool eat(char c) {
        ws();
        if (*s == c) {
            ++s;
            return true;
        }
        return false;
    }
    double parse() {
        double v = expr();
        ws();
        if (*s != 0 && ok) {
            ok = false;
            err = "Unexpected trailing characters";
        }
        return v;
    }
    double expr() {
        double v = term();
        while (ok) {
            ws();
            if (*s == '+') {
                ++s;
                v += term();
            } else if (*s == '-') {
                ++s;
                v -= term();
            } else break;
        }
        return v;
    }
    double term() {
        double v = power();
        while (ok) {
            ws();
            if (*s == '*') {
                ++s;
                v *= power();
            } else if (*s == '/') {
                ++s;
                double d = power();
                if (d == 0.0) {
                    ok = false;
                    err = "Division by zero";
                    return 0.0;
                }
                v /= d;
            } else if (*s == '%') {
                ++s;
                double d = power();
                if (d == 0.0) {
                    ok = false;
                    err = "Modulo by zero";
                    return 0.0;
                }
                v = fmod(v, d);
            } else break;
        }
        return v;
    }
    double power() {
        double v = unary();
        ws();
        if (*s == '^') {
            ++s;
            v = pow(v, power());
        }
        return v;
    }
    double unary() {
        ws();
        if (*s == '-') {
            ++s;
            return -unary();
        }
        if (*s == '+') {
            ++s;
            return unary();
        }
        return primary();
    }
    double primary() {
        ws();
        if (*s == '(') {
            ++s;
            double v = expr();
            if (!eat(')')) {
                ok = false;
                err = "Missing ')'";
            }
            return v;
        }
        if ((*s >= '0' && *s <= '9') || *s == '.') {
            char* end = nullptr;
            double v = strtod(s, &end);
            if (end == s) {
                ok = false;
                err = "Bad number";
                return 0.0;
            }
            s = end;
            return v;
        }
        if ((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z')) {
            char name[16];
            int n = 0;
            while (((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9')) && n < 15) {
                name[n++] = static_cast<char>(tolower(static_cast<unsigned char>(*s)));
                ++s;
            }
            name[n] = 0;
            ws();
            if (!eat('(')) {
                if (strcmp(name, "pi") == 0) return 3.14159265358979323846;
                if (strcmp(name, "e") == 0) return 2.71828182845904523536;
                if (strcmp(name, "tau") == 0) return 6.28318530717958647692;
                ok = false;
                err = "Unknown name";
                return 0.0;
            }
            // Function call: supports one or two comma separated arguments.
            double a = expr();
            double b = 0.0;
            bool two = false;
            if (eat(',')) {
                b = expr();
                two = true;
            }
            if (!eat(')')) {
                ok = false;
                err = "Missing ')'";
                return 0.0;
            }
            if (strcmp(name, "sqrt") == 0) {
                if (a < 0) { ok = false; err = "sqrt of negative"; return 0.0; }
                return sqrt(a);
            }
            if (strcmp(name, "sin") == 0) return sin(a);
            if (strcmp(name, "cos") == 0) return cos(a);
            if (strcmp(name, "tan") == 0) return tan(a);
            if (strcmp(name, "abs") == 0) return fabs(a);
            if (strcmp(name, "floor") == 0) return floor(a);
            if (strcmp(name, "ceil") == 0) return ceil(a);
            if (strcmp(name, "round") == 0) return round(a);
            if (strcmp(name, "ln") == 0) { if (a <= 0) { ok = false; err = "ln domain error"; return 0.0; } return log(a); }
            if (strcmp(name, "log") == 0) { if (a <= 0) { ok = false; err = "log domain error"; return 0.0; } return log10(a); }
            if (strcmp(name, "min") == 0 && two) return std::min(a, b);
            if (strcmp(name, "max") == 0 && two) return std::max(a, b);
            if (strcmp(name, "pow") == 0 && two) return pow(a, b);
            ok = false;
            err = "Unknown function";
            return 0.0;
        }
        ok = false;
        err = "Unexpected character";
        return 0.0;
    }
};

std::string formatNumber(double v) {
    if (!std::isfinite(v)) return "undefined";
    char buf[64];
    if (fabs(v - round(v)) < 1e-9 && fabs(v) < 1e15) snprintf(buf, sizeof(buf), "%.0f", v);
    else snprintf(buf, sizeof(buf), "%.6g", v);
    return buf;
}

// Parses up to three coordinate numbers separated by spaces or commas.
bool parseCoords(const std::string& text, double& x, double& y, double& z, int& count) {
    std::string cleaned = text;
    for (char& c : cleaned) if (c == ',' || c == ';') c = ' ';
    std::istringstream ss(cleaned);
    double vals[3] = {0, 0, 0};
    count = 0;
    std::string tok;
    while (ss >> tok && count < 3) {
        char* end = nullptr;
        double v = strtod(tok.c_str(), &end);
        if (end == tok.c_str() || *end != 0) return false;
        vals[count++] = v;
    }
    if (count == 0) return false;
    if (count == 1) { x = vals[0]; y = 64.0; z = 0.0; return true; }
    if (count == 2) { x = vals[0]; y = 64.0; z = vals[1]; return true; }
    x = vals[0]; y = vals[1]; z = vals[2];
    return true;
}

// Modal window chrome shared by all sub-panels.
struct ModalScope {
    float w = 0, h = 0;
    bool open = false;
};

} // namespace

void ClickGUI::drawFavoritesPanel(float w, float h) {
    loadFavorites();
    auto& mm = ModuleManager::get();
    ImGui::TextWrapped("Modules marked as favorites in their settings drawer. Tap Open to jump straight to its settings.");
    ImGui::Spacing();
    ImGui::BeginChild("##fav_scroll", ImVec2(w, h - 64.0f * k), 0, ImGuiWindowFlags_NoBackground);
    std::vector<std::string> snapshot = favorites_;
    bool changed = false;
    if (snapshot.empty()) {
        ImGui::TextDisabled("No favorites yet.");
    }
    for (const auto& id : snapshot) {
        Module* m = mm.find(id);
        ImGui::PushID(id.c_str());
        if (!m) {
            ImGui::TextDisabled("%s (removed module)", id.c_str());
            ImGui::PopID();
            continue;
        }
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(m->name().c_str());
        ImGui::SameLine(ImGui::GetWindowWidth() - 190.0f * k);
        if (ImGui::Button("Open", ImVec2(84.0f * k, 0))) {
            selected_ = m;
            sidebar_ = SideAll;
            panel_ = -1;
        }
        ImGui::SameLine();
        if (ImGui::Button("Remove", ImVec2(90.0f * k, 0))) {
            toggleFavorite(id);
            changed = true;
        }
        ImGui::Separator();
        ImGui::PopID();
    }
    (void)changed;
    ImGui::EndChild();
}

void ClickGUI::drawProfilesPanel(float w, float h) {
    auto& cfg = ConfigManager::get();
    auto& mm = ModuleManager::get();
    const std::string active = cfg.activeProfile();

    ImGui::BeginChild("##profiles_scroll", ImVec2(w, h - 44.0f * k), 0, ImGuiWindowFlags_NoBackground);
    ImGui::TextWrapped("Active profile: %s", active.c_str());
    ImGui::Spacing();

    // Save / create row.
    ImGui::SetNextItemWidth(w - 300.0f * k);
    ImGui::InputTextWithHint("##newprof", "New profile name", newProfileName_, sizeof(newProfileName_));
    ImGui::SameLine();
    if (ImGui::Button("Save Current", ImVec2(132.0f * k, 0))) {
        mm.saveActive();
        setStatus("Saved current state to '" + active + "'");
    }
    ImGui::SameLine();
    if (ImGui::Button("Save As New", ImVec2(132.0f * k, 0))) {
        std::string name(newProfileName_);
        while (!name.empty() && name.back() == ' ') name.pop_back();
        if (name.empty()) {
            setStatus("Type a profile name first", true);
        } else if (name == "Default" || cfg.hasProfile(name)) {
            setStatus("A profile named '" + name + "' already exists", true);
        } else {
            mm.saveProfileAs(name);
            setStatus("Saved current state as '" + name + "'");
            newProfileName_[0] = 0;
        }
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // Profile list.
    const std::vector<std::string> names = cfg.profileNames();
    const int64_t now = nowMs();
    for (size_t i = 0; i < names.size(); ++i) {
        const std::string& name = names[i];
        ImGui::PushID(static_cast<int>(i) * 31 + 1);
        const bool isActive = (name == active);
        ImGui::AlignTextToFramePadding();
        if (isActive) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(242 / 255.0f, 72 / 255.0f, 152 / 255.0f, 1.0f));
        ImGui::TextUnformatted(name.c_str());
        if (isActive) ImGui::PopStyleColor();
        if (isActive) {
            ImGui::SameLine();
            ImGui::TextDisabled("(active)");
        }
        const float btnW = 78.0f * k;
        ImGui::SameLine(ImGui::GetWindowWidth() - (btnW * 3.0f + 16.0f * k + 8.0f * k));
        if (ImGui::Button("Load", ImVec2(btnW, 0)) && !isActive) {
            mm.loadProfile(name);
            setStatus("Loaded profile '" + name + "'");
        }
        ImGui::SameLine();
        if (ImGui::Button("Export", ImVec2(btnW, 0))) {
            std::string path = cfg.exportProfile(name);
            if (!path.empty()) {
                bridge::copyToClipboard(path);
                setStatus("Exported to " + path + " (path copied)");
            } else {
                setStatus("Export failed", true);
            }
        }
        ImGui::SameLine();
        if (name == "Default") {
            ImGui::BeginDisabled();
            ImGui::Button("Delete", ImVec2(btnW, 0));
            ImGui::EndDisabled();
        } else {
            const bool confirming = confirmDeleteIdx_ == static_cast<int>(i) && now < confirmDeleteUntil_;
            if (ImGui::Button(confirming ? "Confirm?" : "Delete", ImVec2(btnW, 0))) {
                if (confirming) {
                    const std::string del = name;
                    confirmDeleteIdx_ = -1;
                    ImGui::PopID();
                    // Deleting may reload the active profile; break out of the list and finish the frame.
                    mm.deleteProfile(del);
                    setStatus("Deleted profile '" + del + "'");
                    ImGui::EndChild();
                    return;
                }
                confirmDeleteIdx_ = static_cast<int>(i);
                confirmDeleteUntil_ = now + 2500;
            }
        }
        if (confirmDeleteIdx_ == static_cast<int>(i) && now >= confirmDeleteUntil_) confirmDeleteIdx_ = -1;
        ImGui::Separator();
        ImGui::PopID();
    }

    ImGui::Spacing();
    if (ImGui::CollapsingHeader("Import profile from file", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::SetNextItemWidth(w - 112.0f * k);
        ImGui::InputTextWithHint("##importpath", "/path/to/profile.json", importPath_, sizeof(importPath_));
        ImGui::SameLine();
        if (ImGui::Button("Import", ImVec2(100.0f * k, 0))) {
            std::string name(newProfileName_);
            while (!name.empty() && name.back() == ' ') name.pop_back();
            if (name.empty()) name = "Imported";
            if (cfg.importProfile(name, importPath_)) {
                setStatus("Imported '" + name + "' from " + importPath_);
                newProfileName_[0] = 0;
            } else {
                setStatus("Import failed (file missing, invalid JSON or name clash)", true);
            }
        }
    }

    if (ImGui::CollapsingHeader("Per-server auto profiles", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::TextWrapped("When the engine reports you joined a server with this address, the assigned profile loads automatically.");
        ImGui::SetNextItemWidth(w * 0.42f);
        ImGui::InputTextWithHint("##serveraddr", "play.example.net:19132", serverAddr_, sizeof(serverAddr_));
        ImGui::SameLine();
        const int activeIdx = std::clamp(serverProfileIdx_, 0, std::max(0, static_cast<int>(names.size()) - 1));
        const std::string curName = names.empty() ? "-" : names[activeIdx];
        if (ImGui::Button(("Profile: " + curName + "##cycle").c_str(), ImVec2(w * 0.30f, 0)) && !names.empty()) {
            serverProfileIdx_ = (activeIdx + 1) % static_cast<int>(names.size());
        }
        ImGui::SameLine();
        if (ImGui::Button("Assign", ImVec2(90.0f * k, 0))) {
            std::string addr(serverAddr_);
            while (!addr.empty() && addr.back() == ' ') addr.pop_back();
            if (addr.empty() || names.empty()) {
                setStatus("Enter a server address first", true);
            } else {
                cfg.setPerServerProfile(addr, names[activeIdx]);
                cfg.save();
                setStatus("Assigned " + addr + " -> " + names[activeIdx]);
            }
        }
        const auto entries = cfg.perServerEntries();
        if (entries.empty()) ImGui::TextDisabled("No per-server bindings yet.");
        for (const auto& e : entries) {
            ImGui::PushID(e.first.c_str());
            ImGui::BulletText("%s  ->  %s", e.first.c_str(), e.second.c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton("Remove")) {
                cfg.clearPerServerProfile(e.first);
                cfg.save();
            }
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
}

void ClickGUI::drawSettingsPanel(float w, float h) {
    ImGui::BeginChild("##settings_scroll", ImVec2(w, h - 44.0f * k), 0, ImGuiWindowFlags_NoBackground);
    auto& cfg = ConfigManager::get();
    auto& mm = ModuleManager::get();
    const int64_t now = nowMs();

    ImGui::TextUnformatted("Runtime");
    ImGui::Separator();
    ImGui::BulletText("SkyNox Client 1.0.0  |  %s", "com.rocksky.skynox");
    ImGui::BulletText("Minecraft: %s", bridge::minecraftVersionName().c_str());
    ImGui::BulletText("Device: %s", bridge::deviceSummary().c_str());
    ImGui::BulletText("Surface: %d x %d  |  %d FPS  |  frame %.1f ms", g_rt.screenW.load(), g_rt.screenH.load(), g_rt.fps.load(),
                      g_rt.frameMs.load());
    ImGui::BulletText("Modules: %d enabled of %d", mm.enabledCount(), static_cast<int>(mm.modules().size()));
    ImGui::BulletText("Engine hooked: %s", g_game.engineHooked.load() ? "yes" : "no (engine-gated modules are inactive)");
    ImGui::BulletText("Signature store: %s", PatternScanner::loadedSummary().c_str());
    ImGui::BulletText("ShadowHook: %s, %d inline hook(s) active", HookManager::available() ? "available" : "unavailable", HookManager::installedCount());
    ImGui::BulletText("Config directory: %s", cfg.dir().c_str());
    ImGui::BulletText("Log file: %s", logFilePath().c_str());

    ImGui::Spacing();
    ImGui::TextUnformatted("Actions");
    ImGui::Separator();
    if (ImGui::Button("Open HUD Editor", ImVec2(180.0f * k, 0))) {
        panel_ = -1;
        g_rt.hudEditorOpen.store(true);
        g_rt.clickGuiOpen.store(false);
    }
    ImGui::SameLine();
    if (ImGui::Button("Save Active Profile", ImVec2(180.0f * k, 0))) {
        mm.saveActive();
        setStatus("Active profile saved");
    }
    ImGui::SameLine();
    if (ImGui::Button("Export Active Profile", ImVec2(190.0f * k, 0))) {
        std::string path = cfg.exportProfile(cfg.activeProfile());
        if (!path.empty()) {
            bridge::copyToClipboard(path);
            setStatus("Exported to " + path + " (path copied)");
        } else {
            setStatus("Export failed", true);
        }
    }
    if (ImGui::Button("Copy Log Path", ImVec2(180.0f * k, 0))) {
        bridge::copyToClipboard(logFilePath());
        setStatus("Log path copied to clipboard");
    }
    ImGui::SameLine();
    if (ImGui::Button("Tidy Safe Modules", ImVec2(180.0f * k, 0))) {
        mm.clearAllModifiers();
        mm.saveActive();
        setStatus("Disabled everything except light HUD modules");
    }
    ImGui::SameLine();
    if (confirmResetAll_ && now < confirmResetUntil_) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(200 / 255.0f, 50 / 255.0f, 70 / 255.0f, 1.0f));
        if (ImGui::Button("Confirm Reset All", ImVec2(190.0f * k, 0))) {
            mm.resetAllState();
            mm.saveActive();
            confirmResetAll_ = false;
            selected_ = nullptr;
            setStatus("All modules reset to defaults");
        }
        ImGui::PopStyleColor();
    } else {
        if (ImGui::Button("Reset All Modules", ImVec2(190.0f * k, 0))) {
            confirmResetAll_ = true;
            confirmResetUntil_ = now + 3000;
        }
    }

    ImGui::Spacing();
    ImGui::TextUnformatted("About");
    ImGui::Separator();
    ImGui::TextWrapped("SkyNox is rendered inside Minecraft's own EGL surface. Post-processing runs through a GLES3 shader chain and the "
                       "interface is Dear ImGui driven by events intercepted before the game sees them. There is no overlay window and no "
                       "screen-capture permission involved.");
    ImGui::EndChild();
}


void ClickGUI::drawCalculatorPanel(float w, float h) {
    ImGui::TextWrapped("Expressions support + - * / %% ^, parentheses, pi, e, tau and functions sqrt, sin, cos, tan, abs, floor, ceil, round, ln, log, min, max, pow.");
    ImGui::Spacing();
    ImGui::SetNextItemWidth(w - 104.0f * k);
    bool enter = ImGui::InputTextWithHint("##calcexpr", "e.g. (120*8 - 34) / 8", calcExpr_, sizeof(calcExpr_), ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if (ImGui::Button("=", ImVec2(88.0f * k, 0)) || enter) {
        ExprParser p{calcExpr_};
        // Allow "x" as multiplication in coordinate style input only; expressions use '*'.
        double v = p.parse();
        if (p.ok && std::isfinite(v)) {
            calcOutput_ = std::string(calcExpr_) + " = " + formatNumber(v);
            calcError_ = false;
        } else {
            calcOutput_ = std::string("Error: ") + (p.err[0] ? p.err : "invalid expression");
            calcError_ = true;
        }
        calcHasResult_ = true;
        // Also try coordinate conversion for portal math.
        double x = 0, y = 0, z = 0;
        int count = 0;
        calcPortal_.clear();
        if (parseCoords(calcExpr_, x, y, z, count)) {
            char buf[192];
            if (count <= 2) {
                snprintf(buf, sizeof(buf), "Overworld X %.1f, Z %.1f  <->  Nether X %.2f, Z %.2f", x, z, x / 8.0, z / 8.0);
            } else {
                snprintf(buf, sizeof(buf), "Overworld X %.1f Y %.1f Z %.1f  <->  Nether X %.2f Y %.1f Z %.2f", x, y, z, x / 8.0, y, z / 8.0);
            }
            calcPortal_ = buf;
        }
    }
    ImGui::Spacing();
    if (calcHasResult_) {
        if (calcError_) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 96 / 255.0f, 108 / 255.0f, 1.0f));
        ImGui::TextWrapped("%s", calcOutput_.c_str());
        if (calcError_) ImGui::PopStyleColor();
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::TextUnformatted("Portal coordinate pairing");
    ImGui::TextWrapped("Type coordinates as \"X Z\" or \"X Y Z\" above and press = (Overworld <-> Nether uses the 1:8 scale).");
    if (!calcPortal_.empty()) {
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(96 / 255.0f, 230 / 255.0f, 160 / 255.0f, 1.0f));
        ImGui::TextWrapped("%s", calcPortal_.c_str());
        ImGui::PopStyleColor();
    }
    if (calcHasResult_) {
        ImGui::Spacing();
        if (ImGui::Button("Copy Result", ImVec2(150.0f * k, 0))) {
            bridge::copyToClipboard(calcPortal_.empty() ? calcOutput_ : (calcOutput_ + "\n" + calcPortal_));
            setStatus("Copied to clipboard");
        }
    }
}

void ClickGUI::drawNotesPanel(float w, float h) {
    Module* notes = ModuleManager::get().find("notes");
    if (!notesLoaded_) {
        notesLoaded_ = true;
        if (notes) snprintf(notesBuf_, sizeof(notesBuf_), "%s", notes->getString("text").substr(0, sizeof(notesBuf_) - 1).c_str());
    }
    ImGui::TextWrapped("Quick scratchpad. Text is stored in the 'notes' module setting and saved with your profile.");
    ImGui::Spacing();
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(12.0f * k, 10.0f * k));
    bool edited = ImGui::InputTextMultiline("##notesbody", notesBuf_, sizeof(notesBuf_), ImVec2(w, h - 110.0f * k));
    bool deactivated = ImGui::IsItemDeactivatedAfterEdit();
    ImGui::PopStyleVar();
    if (notes && edited) notes->setString("text", notesBuf_);
    if (notes && deactivated) ModuleManager::get().saveActive();
    ImGui::Spacing();
    if (ImGui::Button("Save", ImVec2(110.0f * k, 0))) {
        if (notes) notes->setString("text", notesBuf_);
        ModuleManager::get().saveActive();
        setStatus("Notes saved");
    }
    ImGui::SameLine();
    if (ImGui::Button("Copy", ImVec2(110.0f * k, 0))) {
        bridge::copyToClipboard(notesBuf_);
        setStatus("Notes copied to clipboard");
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear", ImVec2(110.0f * k, 0))) {
        notesBuf_[0] = 0;
        if (notes) notes->setString("text", "");
        ModuleManager::get().saveActive();
    }
}

void ClickGUI::drawCrashLogPanel(float w, float h) {
    const int64_t now = nowMs();
    if (!crashLoaded_ || now - crashLoadedAt_ > 2500) {
        crashLoaded_ = true;
        crashLoadedAt_ = now;
        crashText_.clear();
        std::string nativePath = logDirPath() + "/native_crash.log";
        std::string native;
        if (readFileAll(nativePath, native) && !native.empty()) {
            crashText_ = "== Native crash tombstone (" + nativePath + ") ==\n" + native;
            if (crashText_.size() > 20000) crashText_ = crashText_.substr(crashText_.size() - 20000);
        }
        crashText_ += "\n\n== SkyNox log (tail) ==\n" + logReadTail(12000);
    }
    ImGui::TextWrapped("Latest native tombstone (if any) followed by the tail of the SkyNox log. Refreshes automatically.");
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(10 / 255.0f, 9 / 255.0f, 16 / 255.0f, 0.9f));
    ImGui::BeginChild("##crashscroll", ImVec2(w, h - 104.0f * k), 0);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(200 / 255.0f, 196 / 255.0f, 216 / 255.0f, 1.0f));
    ImGui::TextUnformatted(crashText_.c_str());
    ImGui::PopStyleColor();
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::Spacing();
    if (ImGui::Button("Refresh", ImVec2(120.0f * k, 0))) {
        crashLoaded_ = false;
    }
    ImGui::SameLine();
    if (ImGui::Button("Copy Log", ImVec2(120.0f * k, 0))) {
        bridge::copyToClipboard(crashText_);
        setStatus("Crash log copied to clipboard");
    }
}

void ClickGUI::drawModal(int width, int height) {
    const float mw = std::min(static_cast<float>(width) * 0.86f, 760.0f * k);
    const float mh = std::min(static_cast<float>(height) * 0.86f, 640.0f * k);
    const float mx = (static_cast<float>(width) - mw) * 0.5f;
    const float my = (static_cast<float>(height) - mh) * 0.5f;

    ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), ImVec2(static_cast<float>(width), static_cast<float>(height)), IM_COL32(4, 3, 8, 150));

    ImGui::SetNextWindowPos(ImVec2(mx, my));
    ImGui::SetNextWindowSize(ImVec2(mw, mh));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22.0f * k, 18.0f * k));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(19 / 255.0f, 17 / 255.0f, 28 / 255.0f, 0.985f));
    ImGui::Begin("##skynox_modal", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBringToFrontOnFocus);
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 a(mx, my), b(mx + mw, my + mh);
        dl->AddRectFilled(ImVec2(a.x + 3, a.y + 8), ImVec2(b.x + 3, b.y + 8), IM_COL32(0, 0, 0, 120), 20.0f * k);
        theme::brandGradientOutline(dl, a, b, 20.0f * k, 1.8f);
    }
    const int pid = std::clamp(panel_, 0, 5);
    ImGui::PushFont(theme::fontBold);
    const char* title = kPanelTitles[pid];
    if (pid == 5) {
        // Favorites panel doubles as the module favorites list inside the ClickGUI.
        title = "Favorites & Server Pinger";
    }
    ImGui::TextUnformatted(title);
    ImGui::PopFont();
    ImGui::SameLine(ImGui::GetWindowWidth() - 92.0f * k);
    if (ImGui::Button("Done", ImVec2(84.0f * k, 0))) {
        panel_ = -1;
        if (sidebar_ == SideProfiles) sidebar_ = SideAll;
        if (sidebar_ == SideSettings) sidebar_ = SideAll;
        ImGui::End();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
        return;
    }
    ImGui::Separator();
    ImGui::Spacing();

    const float cw = ImGui::GetContentRegionAvail().x;
    const float ch = ImGui::GetContentRegionAvail().y;
    switch (pid) {
        case 0: drawProfilesPanel(cw, ch); break;
        case 1: drawSettingsPanel(cw, ch); break;
        case 2: drawCalculatorPanel(cw, ch); break;
        case 3: drawNotesPanel(cw, ch); break;
        case 4: drawCrashLogPanel(cw, ch); break;
        default: drawFavoritesPanel(cw, ch); break;
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

void ClickGUI::draw(int width, int height) {
    loadFavorites();
    const float W = static_cast<float>(width), H = static_cast<float>(height);
    auto& mm = ModuleManager::get();

    // ---- keybind capture ------------------------------------------------------------------
    if (bindingModule_ && !bindingTouch_) {
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            bindingModule_ = nullptr;
            g_rt.keybindCapture.store(false);
        } else {
            int androidKey = 0;
            if (capturePressedKey(&androidKey) != 0) {
                Module* m = bindingModule_;
                bindingModule_ = nullptr;
                g_rt.keybindCapture.store(false);
                bool exists = false;
                for (const auto& up : mm.modules()) if (up.get() == m) { exists = true; break; }
                if (exists && m) {
                    m->keybindEnabled = true;
                    m->keyCode = androidKey;
                    mm.saveActive();
                    // Keybindings are matched against Android keycodes by InputInterceptor.
                    setStatus(std::string(m->name()) + " bound to Android keycode " + std::to_string(androidKey));
                }
            }
        }
    }
    // Drop a stale binding if the drawer was closed.
    if (bindingModule_ && selected_ == nullptr) {
        bindingModule_ = nullptr;
        g_rt.keybindCapture.store(false);
    }

    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    bg->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), IM_COL32(6, 5, 11, 178));
    // Brand glow blobs behind the glass window.
    bg->AddCircleFilled(ImVec2(W * 0.06f, H * 0.04f), H * 0.52f, IM_COL32(255, 96, 108, 26), 56);
    bg->AddCircleFilled(ImVec2(W * 0.95f, H * 0.98f), H * 0.58f, IM_COL32(178, 82, 255, 30), 56);
    bg->AddCircleFilled(ImVec2(W * 0.56f, H * 0.46f), H * 0.40f, IM_COL32(242, 72, 152, 12), 56);

    const float margin = std::clamp(std::min(W, H) * 0.032f, 10.0f, 28.0f);
    ImVec2 wa(margin, margin), wb(W - margin, H - margin);
    ImGui::SetNextWindowPos(wa);
    ImGui::SetNextWindowSize(ImVec2(wb.x - wa.x, wb.y - wa.y));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
    ImGui::Begin("##skynox_clickgui", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNav |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(wa.x + 3, wa.y + 8), ImVec2(wb.x + 3, wb.y + 8), IM_COL32(0, 0, 0, 110), 22.0f * k);
    dl->AddRectFilled(wa, wb, IM_COL32(14, 12, 23, 250), 22.0f * k);
    // Glass sheen on the top-left.
    dl->AddRectFilledMultiColor(wa, ImVec2(wa.x + (wb.x - wa.x) * 0.5f, wa.y + (wb.y - wa.y) * 0.30f),
                                IM_COL32(255, 255, 255, 9), IM_COL32(255, 255, 255, 0), IM_COL32(255, 255, 255, 0), IM_COL32(242, 72, 152, 8));
    theme::brandGradientOutline(dl, wa, wb, 22.0f * k, 1.6f);

    const float sidebarW = std::clamp(W * 0.155f, 178.0f * k, 232.0f * k);
    drawSidebar(dl, ImVec2(wa.x, wa.y), ImVec2(sidebarW, wb.y - wa.y));
    dl->AddLine(ImVec2(wa.x + sidebarW, wa.y + 14.0f * k), ImVec2(wa.x + sidebarW, wb.y - 14.0f * k), Stroke, 1.0f);

    const float contentX = wa.x + sidebarW + 16.0f * k;
    const float contentW = wb.x - 14.0f * k - contentX;
    const float topH = 56.0f * k;
    const float contentY = wa.y + 10.0f * k;
    drawTopBar(dl, ImVec2(contentX, contentY), ImVec2(contentW, topH));

    const float gridY = contentY + topH + 10.0f * k;
    const float gridH = wb.y - 12.0f * k - gridY;
    const float drawerW = std::clamp(contentW * 0.34f, 300.0f * k, 392.0f * k);
    float gridW = contentW;
    bool drawerFits = false;
    if (selected_ != nullptr) {
        if (contentW - drawerW - 12.0f * k >= 250.0f * k) {
            gridW = contentW - drawerW - 12.0f * k;
            drawerFits = true;
        }
    }
    if (gridH > 40.0f * k) drawGrid(dl, ImVec2(contentX, gridY), ImVec2(gridW, gridH));
    if (selected_ != nullptr) {
        ImVec2 dPos(contentX + contentW - drawerW, gridY);
        drawDrawer(dl, dPos, ImVec2(drawerW, gridH));
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);

    if (panel_ >= 0) drawModal(width, height);

    // Status pill (favorites, export paths, bind confirmations).
    if (statusActive()) {
        const int64_t left = statusUntil_ - nowMs();
        float fade = std::clamp(static_cast<float>(left) / 400.0f, 0.0f, 1.0f);
        ImDrawList* fg = ImGui::GetForegroundDrawList();
        ImFont* f = fontBold ? fontBold : fontRegular;
        if (f) {
            float fs = baseFontPx * 0.72f;
            ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0.0f, statusMsg_.c_str());
            float padX = 20.0f * k, padY = 10.0f * k;
            float pillW = std::min(ts.x + padX * 2, W - 40.0f * k);
            ImVec2 a(W * 0.5f - pillW * 0.5f, H - 66.0f * k), b(a.x + pillW, a.y + fs + padY * 2);
            fg->AddRectFilled(ImVec2(a.x + 2, a.y + 4), ImVec2(b.x + 2, b.y + 4), IM_COL32(0, 0, 0, 110), (b.y - a.y) * 0.5f);
            fg->AddRectFilled(a, b, alpha(IM_COL32(26, 21, 42, 255), 0.97f * fade), (b.y - a.y) * 0.5f);
            fg->AddRect(a, b, alpha(statusError_ ? Bad : Magenta, 0.85f * fade), (b.y - a.y) * 0.5f, 0, 1.5f);
            fg->PushClipRect(ImVec2(a.x + padX, a.y), ImVec2(b.x - padX, b.y), true);
            fg->AddText(f, fs, ImVec2(a.x + padX, a.y + padY), alpha(statusError_ ? IM_COL32(255, 190, 190, 255) : TextPrimary, fade), statusMsg_.c_str());
            fg->PopClipRect();
        }
    }
}

} // namespace skynox::ui
