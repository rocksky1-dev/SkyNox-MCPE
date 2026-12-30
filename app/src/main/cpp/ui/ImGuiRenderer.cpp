#include "ui/ImGuiRenderer.hpp"
#include "ui/SkyNoxTheme.hpp"
#include "ui/VectorIcons.hpp"
#include "ui/ClickGUI.hpp"
#include "ui/HudEditor.hpp"

#include "core/GameState.hpp"
#include "core/InputInterceptor.hpp"
#include "core/Logger.hpp"
#include "modules/ModuleManager.hpp"
#include "modules/hud/HudModule.hpp"

#include "imgui.h"
#include "imgui_impl_opengl3.h"

#include <android/asset_manager.h>
#include <android/keycodes.h>
#include <GLES3/gl3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <vector>

namespace skynox {
namespace {

constexpr float kDesignFontPx = 22.0f; // layout unit reference (theme::k == baseFontPx / 22)

int64_t nowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

// Reads a whole asset file into a malloc'd buffer (ownership transferred to ImGui).
void* readAsset(AAssetManager* mgr, const char* path, size_t* outSize) {
    if (!mgr) return nullptr;
    AAsset* asset = AAssetManager_open(mgr, path, AASSET_MODE_BUFFER);
    if (!asset) return nullptr;
    off_t len = AAsset_getLength(asset);
    if (len <= 0 || len > 32 * 1024 * 1024) {
        AAsset_close(asset);
        return nullptr;
    }
    void* data = malloc(static_cast<size_t>(len));
    if (!data) {
        AAsset_close(asset);
        return nullptr;
    }
    int read = AAsset_read(asset, data, static_cast<size_t>(len));
    AAsset_close(asset);
    if (read != len) {
        free(data);
        return nullptr;
    }
    *outSize = static_cast<size_t>(len);
    return data;
}

std::mutex g_toastMutex;
std::vector<std::string> g_pendingToasts;

int desiredBasePx(int width, int height) {
    int mn = std::min(width, height);
    // Phones in landscape are ~1080 px tall: 34 px base (~15 pt) keeps cards readable without
    // wasting space. Tablets get proportionally larger type.
    float px = static_cast<float>(mn) * 0.032f;
    return static_cast<int>(std::clamp(px, 20.0f, 46.0f) + 0.5f);
}

} // namespace

ImGuiRenderer& ImGuiRenderer::get() {
    static ImGuiRenderer instance;
    return instance;
}

void ImGuiRenderer::setAssetManager(AAssetManager* manager) {
    assets_ = manager;
}

void ImGuiRenderer::onSurfaceResized(int width, int height) {
    surfaceW_ = width;
    surfaceH_ = height;
}

std::string ImGuiRenderer::keyName(int keyCode) {
    if (keyCode == 0) return "None";
    if (keyCode >= AKEYCODE_A && keyCode <= AKEYCODE_Z) {
        return std::string(1, static_cast<char>('A' + (keyCode - AKEYCODE_A)));
    }
    if (keyCode >= AKEYCODE_0 && keyCode <= AKEYCODE_9) {
        return std::string(1, static_cast<char>('0' + (keyCode - AKEYCODE_0)));
    }
    switch (keyCode) {
        case AKEYCODE_SPACE: return "Space";
        case AKEYCODE_SHIFT_LEFT: return "L-Shift";
        case AKEYCODE_SHIFT_RIGHT: return "R-Shift";
        case AKEYCODE_CTRL_LEFT: return "L-Ctrl";
        case AKEYCODE_CTRL_RIGHT: return "R-Ctrl";
        case AKEYCODE_ALT_LEFT: return "L-Alt";
        case AKEYCODE_ALT_RIGHT: return "R-Alt";
        case AKEYCODE_TAB: return "Tab";
        case AKEYCODE_ENTER: return "Enter";
        case AKEYCODE_DEL: return "Backspace";
        case AKEYCODE_ESCAPE: return "Esc";
        case AKEYCODE_DPAD_UP: return "Up";
        case AKEYCODE_DPAD_DOWN: return "Down";
        case AKEYCODE_DPAD_LEFT: return "Left";
        case AKEYCODE_DPAD_RIGHT: return "Right";
        case AKEYCODE_COMMA: return ",";
        case AKEYCODE_PERIOD: return ".";
        case AKEYCODE_SLASH: return "/";
        case AKEYCODE_SEMICOLON: return ";";
        case AKEYCODE_APOSTROPHE: return "'";
        case AKEYCODE_LEFT_BRACKET: return "[";
        case AKEYCODE_RIGHT_BRACKET: return "]";
        case AKEYCODE_MINUS: return "-";
        case AKEYCODE_EQUALS: return "=";
        case AKEYCODE_GRAVE: return "`";
        case AKEYCODE_BACKSLASH: return "\\";
        default: break;
    }
    char buf[24];
    snprintf(buf, sizeof(buf), "Key %d", keyCode);
    return buf;
}

void ImGuiRenderer::toast(const std::string& message) {
    std::lock_guard<std::mutex> lock(g_toastMutex);
    if (g_pendingToasts.size() < 8) g_pendingToasts.push_back(message);
}

bool ImGuiRenderer::loadFonts(float basePx) {
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();
    size_t regSize = 0, boldSize = 0;
    void* regData = readAsset(assets_, "fonts/Inter-Regular.ttf", &regSize);
    void* boldData = readAsset(assets_, "fonts/Inter-Bold.ttf", &boldSize);

    ImFont* regular = nullptr;
    ImFont* bold = nullptr;
    if (regData) {
        ImFontConfig cfg;
        cfg.FontDataOwnedByAtlas = true;
        cfg.OversampleH = 2;
        cfg.OversampleV = 1;
        cfg.PixelSnapH = false;
        regular = io.Fonts->AddFontFromMemoryTTF(regData, static_cast<int>(regSize), basePx, &cfg);
    }
    if (boldData) {
        ImFontConfig cfg;
        cfg.FontDataOwnedByAtlas = true;
        cfg.OversampleH = 2;
        cfg.OversampleV = 1;
        cfg.PixelSnapH = false;
        bold = io.Fonts->AddFontFromMemoryTTF(boldData, static_cast<int>(boldSize), basePx, &cfg);
    }
    if (!regular) {
        // Inter assets missing: fall back to ImGui's built-in bitmap font so the UI still works.
        ImFontConfig cfg;
        cfg.SizePixels = basePx;
        regular = io.Fonts->AddFontDefault(&cfg);
        SX_LOGW("ImGuiRenderer: Inter-Regular.ttf not found in assets, using ImGui default font");
    }
    if (!bold) bold = regular;
    io.Fonts->Build();
    theme::fontRegular = regular;
    theme::fontBold = bold;
    theme::baseFontPx = basePx;
    theme::k = basePx / kDesignFontPx;
    hud::g_font = regular;
    hud::g_fontBold = bold;
    return true;
}

bool ImGuiRenderer::init(int width, int height) {
    if (initialized_) return true;
    if (initFailed_) return false;
    IMGUI_CHECKVERSION();
    ImGuiContext* ctx = ImGui::CreateContext();
    if (!ctx) {
        initFailed_ = true;
        SX_LOGE("ImGuiRenderer: ImGui::CreateContext failed");
        return false;
    }
    ImGui::SetCurrentContext(ctx);
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.BackendPlatformName = "skynox_android";
    io.BackendRendererName = "imgui_impl_opengles3";
    io.ConfigFlags |= ImGuiConfigFlags_IsTouchScreen;
    io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;
    io.MouseDrawCursor = false;
    io.ConfigInputTrickleEventQueue = true;

    surfaceW_ = width;
    surfaceH_ = height;
    basePx_ = desiredBasePx(width, height);
    ImGui::StyleColorsDark();
    loadFonts(static_cast<float>(basePx_));
    theme::applyStyle();

    if (!ImGui_ImplOpenGL3_Init("#version 300 es")) {
        SX_LOGE("ImGuiRenderer: ImGui_ImplOpenGL3_Init failed");
        ImGui::DestroyContext(ctx);
        initFailed_ = true;
        return false;
    }
    ui::ClickGUI::get().reset();
    ui::HudEditor::reset();
    initialized_ = true;
    SX_LOGI("ImGuiRenderer: initialized (surface %dx%d, base font %d px)", width, height, basePx_);
    return true;
}

void ImGuiRenderer::shutdown() {
    if (!initialized_) return;
    ui::ClickGUI::get().reset();
    ui::HudEditor::reset();
    ImGui_ImplOpenGL3_Shutdown();
    if (ImGui::GetCurrentContext()) ImGui::DestroyContext();
    initialized_ = false;
    SX_LOGI("ImGuiRenderer: shut down");
}

void ImGuiRenderer::applyUiEvents() {
    ImGuiIO& io = ImGui::GetIO();
    std::vector<UiEvent> events = InputInterceptor::drainUiEvents();
    for (const UiEvent& ev : events) {
        switch (ev.type) {
            case UiEvent::Type::MousePos:
                io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
                io.AddMousePosEvent(ev.x, ev.y);
                break;
            case UiEvent::Type::MouseButton:
                io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
                io.AddMousePosEvent(ev.x, ev.y);
                io.AddMouseButtonEvent(ev.button, ev.down);
                break;
            case UiEvent::Type::Key:
                if (ev.imguiKey != 0) io.AddKeyEvent(static_cast<ImGuiKey>(ev.imguiKey), ev.down);
                break;
            case UiEvent::Type::Text:
                io.AddInputCharacter(ev.codepoint);
                break;
        }
    }
}

void ImGuiRenderer::drawChip(int width, int height) {
    const float size = std::clamp(std::min(width, height) * 0.082f, 52.0f, 104.0f);
    float x = g_rt.chipX.load();
    float y = g_rt.chipY.load();
    if (size <= 0.0f) return;
    if (x <= 0.0f && y <= 0.0f) {
        x = width - size - 14.0f;
        y = height * 0.16f;
        g_rt.chipX.store(x);
        g_rt.chipY.store(y);
    }
    // Keep the chip inside the surface after rotations or resolution changes.
    x = std::clamp(x, 4.0f, std::max(4.0f, width - size - 4.0f));
    y = std::clamp(y, 4.0f, std::max(4.0f, height - size - 4.0f));
    g_rt.chipX.store(x);
    g_rt.chipY.store(y);
    g_rt.chipSize.store(size);

    const ImVec2 center(x + size * 0.5f, y + size * 0.5f);
    const float r = size * 0.5f;
    const ImGuiIO& io = ImGui::GetIO();
    const float dx = io.MousePos.x - center.x, dy = io.MousePos.y - center.y;
    const bool pressed = io.MouseDown[0] && (dx * dx + dy * dy) <= (r * 1.1f) * (r * 1.1f);
    const bool hovered = (dx * dx + dy * dy) <= (r * 1.1f) * (r * 1.1f);
    g_rt.chipHovered.store(pressed);

    // Idle fade: dim while untouched, bright while pressed, gentle breathing otherwise.
    const float t = static_cast<float>(ImGui::GetTime());
    const float breathe = 0.5f + 0.5f * sinf(t * 1.6f);
    const float idle = 0.58f + 0.10f * breathe;
    const float alpha = pressed ? 1.0f : (hovered ? 0.92f : idle);

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    dl->PushClipRect(ImVec2(0, 0), ImVec2(static_cast<float>(width), static_cast<float>(height)), false);

    // Drop shadow + magenta glow.
    dl->AddCircleFilled(ImVec2(center.x + 2.0f, center.y + 5.0f), r * 1.05f, IM_COL32(0, 0, 0, static_cast<int>(90 * alpha)), 44);
    dl->AddCircleFilled(center, r * (1.16f + 0.04f * breathe), theme::alpha(theme::Magenta, 0.14f * alpha), 44);
    dl->AddCircleFilled(center, r, IM_COL32(20, 17, 32, static_cast<int>(238 * alpha)), 44);
    // Gradient ring: crimson -> magenta -> purple painted as three arc segments.
    const float ringW = std::max(2.5f, size * 0.055f);
    dl->PathArcTo(center, r - ringW * 0.5f, -1.5708f, 0.5236f, 20);
    dl->PathStroke(theme::alpha(theme::Crimson, alpha), 0, ringW);
    dl->PathArcTo(center, r - ringW * 0.5f, 0.5236f, 2.6180f, 20);
    dl->PathStroke(theme::alpha(theme::Magenta, alpha), 0, ringW);
    dl->PathArcTo(center, r - ringW * 0.5f, 2.6180f, 4.7124f, 20);
    dl->PathStroke(theme::alpha(theme::Purple, alpha), 0, ringW);

    // Inner disc with gradient tint.
    const float innerR = r * 0.74f;
    dl->AddCircleFilled(center, innerR, IM_COL32(34, 24, 54, static_cast<int>(225 * alpha)), 40);
    dl->AddCircleFilled(ImVec2(center.x - innerR * 0.25f, center.y - innerR * 0.28f), innerR * 0.62f, IM_COL32(242, 72, 152, static_cast<int>(40 * alpha)), 32);

    // Nox mark.
    icons::draw(dl, icons::Icon::Logo, center, size * 0.50f, IM_COL32(248, 247, 252, static_cast<int>(255 * alpha)),
                std::max(1.6f, size * 0.045f));
    dl->PopClipRect();
}

void ImGuiRenderer::drawToasts(int width, int height) {
    const int64_t now = nowMs();
    while (!toasts_.empty() && toasts_.front().expireMs <= now) toasts_.pop_front();
    if (toasts_.empty()) return;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    float y = height * 0.04f;
    for (const auto& tste : toasts_) {
        ImFont* font = theme::fontBold ? theme::fontBold : ImGui::GetFont();
        float fs = theme::baseFontPx * 0.82f;
        ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, tste.text.c_str());
        float padX = 18.0f * theme::k, padY = 10.0f * theme::k;
        ImVec2 a(width * 0.5f - ts.x * 0.5f - padX, y), b(width * 0.5f + ts.x * 0.5f + padX, y + fs + padY * 2);
        dl->AddRectFilled(ImVec2(a.x + 2, a.y + 4), ImVec2(b.x + 2, b.y + 4), IM_COL32(0, 0, 0, 90), (b.y - a.y) * 0.5f);
        dl->AddRectFilled(a, b, IM_COL32(26, 20, 42, 240), (b.y - a.y) * 0.5f);
        dl->AddRect(a, b, theme::alpha(theme::Magenta, 0.7f), (b.y - a.y) * 0.5f, 0, 1.4f);
        dl->AddText(font, fs, ImVec2(a.x + padX, a.y + padY), theme::TextPrimary, tste.text.c_str());
        y = b.y + 8.0f * theme::k;
    }
}

void ImGuiRenderer::renderFrame(int width, int height, float dt) {
    if (width <= 0 || height <= 0) return;
    if (!initialized_ && !init(width, height)) return;

    // Rebuild fonts when the display size class changed substantially (rotation / split-screen).
    const int wantBase = desiredBasePx(width, height);
    if (basePx_ > 0 && abs(wantBase - basePx_) >= std::max(3, basePx_ / 6)) {
        SX_LOGI("ImGuiRenderer: resizing fonts %d -> %d px", basePx_, wantBase);
        basePx_ = wantBase;
        loadFonts(static_cast<float>(basePx_));
        ImGui_ImplOpenGL3_DestroyFontsTexture();
        ImGui_ImplOpenGL3_CreateFontsTexture();
        theme::applyStyle();
    }

    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));
    io.DeltaTime = std::clamp(dt, 1.0f / 240.0f, 0.1f);

    applyUiEvents();

    // Utility modules (calculator, notes, profiles, ...) ask the GUI to open a panel.
    const int reqPanel = g_rt.uiRequestPanel.exchange(-1);
    if (reqPanel >= 0 && !g_rt.hudEditorOpen.load()) {
        g_rt.clickGuiOpen.store(true);
        ui::ClickGUI::get().requestPanel(reqPanel);
    }

    // Escape closes the top-most layer (only when not typing in a text field).
    if (!g_rt.keybindCapture.load() && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        if (ui::ClickGUI::get().anyPanelOpen()) ui::ClickGUI::get().closePanel();
        else if (g_rt.hudEditorOpen.load()) g_rt.hudEditorOpen.store(false);
        else if (g_rt.clickGuiOpen.load()) g_rt.clickGuiOpen.store(false);
    }

    ImGui_ImplOpenGL3_NewFrame();
    ImGui::NewFrame();

    const bool clickGui = g_rt.clickGuiOpen.load();
    const bool hudEditor = g_rt.hudEditorOpen.load();
    const float time = static_cast<float>(ImGui::GetTime());
    ImDrawList* bg = ImGui::GetBackgroundDrawList();

    // Full-screen transparent host windows so ImGui receives mouse state over the whole surface.
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(static_cast<float>(width), static_cast<float>(height)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("##skynox_host", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                     ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNav);
    ImGui::PopStyleVar();
    ImGui::End();

    if (hudEditor) {
        ui::HudEditor::renderEditorBackdrop(bg, width, height);
        ui::HudEditor::renderHud(bg, width, height, true, time);
        ui::HudEditor::drawChrome(width, height);
    } else if (!clickGui) {
        ui::HudEditor::renderHud(bg, width, height, false, time);
        drawChip(width, height);
    }

    if (clickGui) {
        ui::ClickGUI::get().draw(width, height);
        if (g_rt.hudEditorOpen.load() && !hudEditor) {
            // The user pressed "HUD Editor" inside the ClickGUI: close the GUI this frame and let
            // the editor take over from the next frame.
            g_rt.clickGuiOpen.store(false);
            ui::HudEditor::reset();
        }
    }

    const bool modal = ui::ClickGUI::get().anyPanelOpen();
    g_rt.modalOpen.store(modal);
    g_rt.uiCapturing.store(g_rt.clickGuiOpen.load() || g_rt.hudEditorOpen.load() || modal ||
                           g_rt.keybindCapture.load());

    drawToasts(width, height);

    // Flush pending toasts posted from other threads (module actions, keybinds, JNI).
    {
        std::vector<std::string> pending;
        {
            std::lock_guard<std::mutex> lock(g_toastMutex);
            pending.swap(g_pendingToasts);
        }
        for (const auto& msg : pending) {
            if (!msg.empty()) toasts_.push_back({msg, nowMs() + 2600});
        }
        while (toasts_.size() > 3) toasts_.pop_front();
    }

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    ++frameIndex_;
}

} // namespace skynox
