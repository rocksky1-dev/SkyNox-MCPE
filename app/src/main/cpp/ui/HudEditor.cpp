#include "ui/HudEditor.hpp"
#include "ui/SkyNoxTheme.hpp"
#include "ui/VectorIcons.hpp"
#include "ui/ClickGUI.hpp"
#include "ui/ImGuiRenderer.hpp"
#include "modules/ModuleManager.hpp"
#include "modules/hud/HudModule.hpp"
#include "core/GameState.hpp"
#include "core/Logger.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <vector>

namespace skynox::ui {
namespace {

struct Rect {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    float w() const { return x1 - x0; }
    float h() const { return y1 - y0; }
    bool contains(float x, float y) const { return x >= x0 && x <= x1 && y >= y0 && y <= y1; }
};

struct HudLayout {
    ImVec2 contentPos;
    ImVec2 contentSize;
    Rect bg;       // pill including padding
    float padX = 0, padY = 0;
    float radius = 0;
    bool valid = false;
};

struct QuickButton {
    Rect rect;
    Module* module = nullptr;
};

// Editor state (GL thread only).
Module* g_selected = nullptr;
Module* g_dragModule = nullptr;
bool g_dragging = false;
ImVec2 g_dragOffset(0, 0);
Rect g_dragRect;
float g_guideX = -1.0f;
float g_guideY = -1.0f;
bool g_anchorMenuOpen = false;

// Quick buttons shared between GL thread (layout/draw) and input thread (hit test).
std::mutex g_quickMutex;
std::vector<QuickButton> g_quickRects;
std::vector<std::string> g_pendingToggles;

float chromeHeight() {
    return 104.0f * theme::k;
}

Rect chromeRect(int width, int height) {
    float w = std::min(static_cast<float>(width) - 32.0f, 760.0f * theme::k);
    float h = chromeHeight();
    float x0 = (static_cast<float>(width) - w) * 0.5f;
    float y0 = static_cast<float>(height) - h - 18.0f * theme::k;
    return {x0, y0, x0 + w, y0 + h};
}

// Computes the absolute layout for a HUD widget given its anchor + offsets.
HudLayout computeLayout(Module* m, int width, int height, bool editing) {
    HudLayout out;
    auto* hm = static_cast<HudModule*>(m);
    // While editing, hidden widgets are still measured at full scale so they can be re-enabled.
    float scale = std::clamp(m->hud.scale, 0.5f, 2.5f);
    ImVec2 cs = hm->measure(scale);
    if (cs.x < 4.0f) cs.x = 4.0f;
    if (cs.y < 4.0f) cs.y = 4.0f;
    float row = hud::rowHeight(scale);
    out.padX = row * 0.52f;
    out.padY = row * 0.30f;
    out.contentSize = cs;
    float w = cs.x + out.padX * 2.0f;
    float h = cs.y + out.padY * 2.0f;
    float radius = std::clamp(m->hud.radius, 0.0f, 24.0f) * scale;
    out.radius = std::min(radius, h * 0.5f);

    const int anchor = std::clamp(m->hud.anchor, 0, 8);
    const int col = anchor % 3; // 0 left, 1 center, 2 right
    const int rowIdx = anchor / 3; // 0 top, 1 middle, 2 bottom
    const float W = static_cast<float>(width), H = static_cast<float>(height);
    float x = 0.0f, y = 0.0f;
    if (col == 0) x = m->hud.x;
    else if (col == 1) x = (W - w) * 0.5f + m->hud.x;
    else x = W - w - m->hud.x;
    if (rowIdx == 0) y = m->hud.y;
    else if (rowIdx == 1) y = (H - h) * 0.5f + m->hud.y;
    else y = H - h - m->hud.y;

    // Keep the widget on screen. In the editor we never clamp (so negative offsets remain visible
    // when dragging back), but in game we always clamp.
    if (!editing) {
        float margin = 2.0f;
        if (w <= W) x = std::clamp(x, margin, W - w - margin);
        if (h <= H) y = std::clamp(y, margin, H - h - margin);
    }
    out.bg = {x, y, x + w, y + h};
    out.contentPos = ImVec2(x + out.padX, y + out.padY);
    out.valid = true;
    return out;
}

// Inverse of the anchor placement: given the desired top-left, compute x/y offsets.
void applyPositionToOffsets(Module* m, const Rect& rect, int width, int height) {
    const int anchor = std::clamp(m->hud.anchor, 0, 8);
    const int col = anchor % 3;
    const int rowIdx = anchor / 3;
    const float W = static_cast<float>(width), H = static_cast<float>(height);
    float w = rect.w(), h = rect.h();
    float ox = 0.0f, oy = 0.0f;
    if (col == 0) ox = rect.x0;
    else if (col == 1) ox = rect.x0 - (W - w) * 0.5f;
    else ox = W - w - rect.x0;
    if (rowIdx == 0) oy = rect.y0;
    else if (rowIdx == 1) oy = rect.y0 - (H - h) * 0.5f;
    else oy = H - h - rect.y0;
    m->hud.x = ox;
    m->hud.y = oy;
}

void paintWidget(ImDrawList* dl, Module* m, const HudLayout& lay, const HudPaint& paint, float alphaMul,
                 float timeSeconds, bool ghost) {
    auto* hm = static_cast<HudModule*>(m);
    const HudTransform& t = m->hud;
    const float a = std::clamp(t.opacity, 0.0f, 1.0f) * alphaMul;
    if (a > 0.01f) {
        if (t.chroma) {
            ImU32 c0 = hud::animatedAccent(paint, timeSeconds, 0.0f);
            ImU32 c1 = hud::animatedAccent(paint, timeSeconds, 0.5f);
            theme::gradientRect(dl, ImVec2(lay.bg.x0, lay.bg.y0), ImVec2(lay.bg.x1, lay.bg.y1),
                                theme::alpha(c0, a * 0.72f), theme::alpha(c1, a * 0.72f), lay.radius);
        } else {
            dl->AddRectFilled(ImVec2(lay.bg.x0, lay.bg.y0), ImVec2(lay.bg.x1, lay.bg.y1),
                              IM_COL32(12, 10, 20, static_cast<int>(a * 205.0f)), lay.radius);
            // Subtle glass highlight along the top edge.
            dl->AddRectFilled(ImVec2(lay.bg.x0 + lay.radius, lay.bg.y0 + 1.0f),
                              ImVec2(lay.bg.x1 - lay.radius, lay.bg.y0 + 3.0f + 0.01f * lay.bg.h()),
                              IM_COL32(255, 255, 255, static_cast<int>(a * 14.0f)), 2.0f);
        }
    }
    const float bw = std::max(0.0f, t.borderWidth) * (t.scale < 1.0f ? 1.0f : t.scale);
    if (bw > 0.05f) {
        ImU32 bc;
        if (t.chroma) bc = theme::alpha(hud::animatedAccent(paint, timeSeconds, 0.25f), 0.85f * alphaMul);
        else bc = IM_COL32(255, 255, 255, static_cast<int>(46.0f * alphaMul));
        dl->AddRect(ImVec2(lay.bg.x0, lay.bg.y0), ImVec2(lay.bg.x1, lay.bg.y1), bc, lay.radius, 0, bw);
    }

    hud::textShadow = t.textShadow;
    hud::chroma = t.chroma;
    const bool data = hm->hasData();
    if (data) {
        hm->draw(dl, lay.contentPos, t.scale, paint);
    } else {
        std::string label = hm->waitingLabel();
        float fs = hud::fontPx(t.scale) * 0.92f;
        ImVec2 ts = hud::textSize(label, fs, false);
        hud::text(dl, ImVec2(lay.bg.x0 + (lay.bg.w() - ts.x) * 0.5f, lay.bg.y0 + (lay.bg.h() - ts.y) * 0.5f), label, fs,
                  theme::alpha(IM_COL32(169, 162, 190, 255), ghost ? 0.7f : 0.95f), t.textShadow, false);
    }
}

void drawQuickButtons(ImDrawList* dl, int width, int height, float timeSeconds) {
    const float size = 50.0f * theme::k;
    const float gap = 10.0f * theme::k;
    const float x0 = static_cast<float>(width) - size - 10.0f * theme::k;
    float y = static_cast<float>(height) * 0.40f;
    auto& mm = ModuleManager::get();
    std::vector<QuickButton> rects;
    const ImGuiIO& io = ImGui::GetIO();
    for (const auto& up : mm.modules()) {
        Module* m = up.get();
        if (!m->touchButton) continue;
        if (!m->enabled && !m->hasAction()) continue; // quick toggle appears once the module is on
        if (y + size > static_cast<float>(height) - 8.0f) break;
        Rect r{x0, y, x0 + size, y + size};
        rects.push_back({r, m});
        ImVec2 center(x0 + size * 0.5f, y + size * 0.5f);
        const float rad = size * 0.5f;
        const float dx = io.MousePos.x - center.x, dy = io.MousePos.y - center.y;
        const bool pressed = io.MouseDown[0] && (dx * dx + dy * dy) <= rad * rad;

        dl->AddCircleFilled(ImVec2(center.x + 1.5f, center.y + 3.0f), rad, IM_COL32(0, 0, 0, 85), 32);
        dl->AddCircleFilled(center, rad, pressed ? IM_COL32(52, 32, 70, 240) : IM_COL32(22, 18, 34, 215), 32);
        ImU32 ring = m->enabled ? hud::animatedAccent(HudPaint{}, timeSeconds, 0.0f) : IM_COL32(255, 255, 255, 46);
        dl->AddCircle(center, rad - 1.5f, ring, 36, std::max(1.6f, size * 0.045f));
        icons::draw(dl, icons::forCategory(static_cast<int>(m->category())), center, size * 0.5f,
                    m->enabled ? IM_COL32(248, 247, 252, 255) : IM_COL32(169, 162, 190, 210), std::max(1.4f, size * 0.04f));
        y += size + gap;
    }
    std::lock_guard<std::mutex> lock(g_quickMutex);
    g_quickRects.swap(rects);
}

} // namespace

void HudEditor::reset() {
    g_selected = nullptr;
    g_dragModule = nullptr;
    g_dragging = false;
    g_guideX = g_guideY = -1.0f;
    g_anchorMenuOpen = false;
    std::lock_guard<std::mutex> lock(g_quickMutex);
    g_pendingToggles.clear();
}

bool HudEditor::isDragging() {
    return g_dragging;
}

Module* HudEditor::selected() {
    if (g_selected) return g_selected;
    return nullptr;
}

void HudEditor::renderEditorBackdrop(ImDrawList* dl, int width, int height) {
    const float W = static_cast<float>(width), H = static_cast<float>(height);
    dl->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), IM_COL32(7, 6, 13, 150));
    const float step = 32.0f * theme::k;
    for (float x = fmodf(W * 0.5f, step); x < W; x += step) {
        dl->AddLine(ImVec2(x, 0), ImVec2(x, H), IM_COL32(255, 255, 255, 11), 1.0f);
    }
    for (float y = fmodf(H * 0.5f, step); y < H; y += step) {
        dl->AddLine(ImVec2(0, y), ImVec2(W, y), IM_COL32(255, 255, 255, 11), 1.0f);
    }
    // Center axes and safe-area margins.
    dl->AddLine(ImVec2(W * 0.5f, 0), ImVec2(W * 0.5f, H), IM_COL32(242, 72, 152, 70), 1.5f);
    dl->AddLine(ImVec2(0, H * 0.5f), ImVec2(W, H * 0.5f), IM_COL32(242, 72, 152, 70), 1.5f);
    dl->AddRect(ImVec2(12.0f * theme::k, 12.0f * theme::k), ImVec2(W - 12.0f * theme::k, H - 12.0f * theme::k),
                IM_COL32(255, 255, 255, 26), 12.0f * theme::k, 0, 1.5f);
    // Header label.
    if (theme::fontBold) {
        dl->AddText(theme::fontBold, theme::baseFontPx * 0.92f, ImVec2(26.0f * theme::k, 22.0f * theme::k),
                    theme::TextPrimary, "HUD EDITOR");
        dl->AddText(theme::fontRegular, theme::baseFontPx * 0.7f, ImVec2(26.0f * theme::k, 22.0f * theme::k + theme::baseFontPx * 1.02f),
                    theme::TextSecondary, "Drag to move  |  snaps to grid and center lines  |  tap a widget to inspect");
    }
}

void HudEditor::renderHud(ImDrawList* dl, int width, int height, bool editor, float timeSeconds) {
    // Apply quick-button toggles queued by the input thread.
    {
        std::vector<std::string> toggles;
        {
            std::lock_guard<std::mutex> lock(g_quickMutex);
            toggles.swap(g_pendingToggles);
        }
        for (const auto& id : toggles) {
            auto& mm = ModuleManager::get();
            if (Module* m = mm.find(id)) {
                if (m->hasAction()) m->onAction();
                else mm.setEnabled(m, !m->enabled);
            }
        }
    }

    ImGuiIO& io = ImGui::GetIO();
    const float W = static_cast<float>(width), H = static_cast<float>(height);
    dl->PushClipRect(ImVec2(0, 0), ImVec2(W, H), false);

    if (editor) {
        g_guideX = g_guideY = -1.0f;
        const float chromeTop = chromeRect(width, height).y0;
        const bool mouseDown = ImGui::IsMouseDown(ImGuiMouseButton_Left);
        const bool mousePressed = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
        const bool mouseReleased = ImGui::IsMouseReleased(ImGuiMouseButton_Left);
        const float mx = io.MousePos.x, my = io.MousePos.y;
        const float grid = 4.0f * std::max(1.0f, theme::k);
        const float magnet = 14.0f * theme::k;

        if (mouseReleased) g_dragging = false;

        // Draw in reverse order so widgets added later (drawn on top) get hit-tested first.
        auto& mods = ModuleManager::get().modules();
        for (auto it = mods.rbegin(); it != mods.rend(); ++it) {
            Module* m = it->get();
            if (!m->enabled || !m->isHudModule()) continue;
            HudLayout lay = computeLayout(m, width, height, true);
            if (!lay.valid) continue;
            const bool hidden = m->hud.hiddenInEditor;
            const float ghostAlpha = hidden ? 0.30f : 1.0f;

            // Start dragging on press inside the widget.
            if (mousePressed && !g_dragging && my < chromeTop && lay.bg.contains(mx, my)) {
                g_selected = m;
                g_dragModule = m;
                g_dragging = true;
                g_dragOffset = ImVec2(mx - lay.bg.x0, my - lay.bg.y0);
                g_dragRect = lay.bg;
            }
            if (g_dragging && g_dragModule == m) {
                if (mouseDown && my < chromeTop) {
                    float nx = mx - g_dragOffset.x;
                    float ny = my - g_dragOffset.y;
                    float w = g_dragRect.w(), h = g_dragRect.h();
                    // Grid snap.
                    nx = roundf(nx / grid) * grid;
                    ny = roundf(ny / grid) * grid;
                    // Magnetic snap to center X/Y lines.
                    if (fabsf((nx + w * 0.5f) - W * 0.5f) < magnet) {
                        nx = (W - w) * 0.5f;
                        g_guideX = W * 0.5f;
                    }
                    if (fabsf((ny + h * 0.5f) - H * 0.5f) < magnet) {
                        ny = (H - h) * 0.5f;
                        g_guideY = H * 0.5f;
                    }
                    // Magnetic snap to the 12-unit safe margins (left/right/top/bottom).
                    float margin = 12.0f * theme::k;
                    if (fabsf(nx - margin) < magnet) nx = margin;
                    if (fabsf((nx + w) - (W - margin)) < magnet) nx = W - margin - w;
                    if (fabsf(ny - margin) < magnet) ny = margin;
                    if (fabsf((ny + h) - (H - margin)) < magnet) ny = H - margin - h;
                    // Keep at least part of the widget on screen.
                    nx = std::clamp(nx, -w + 48.0f, W - 48.0f);
                    ny = std::clamp(ny, -h + 48.0f, H - 48.0f);
                    Rect moved{nx, ny, nx + w, ny + h};
                    g_dragRect = moved;
                    applyPositionToOffsets(m, moved, width, height);
                    lay = computeLayout(m, width, height, true);
                }
            }

            HudPaint paint;
            paintWidget(dl, m, lay, paint, ghostAlpha, timeSeconds, hidden);

            // Editor overlays.
            const bool sel = (g_selected == m) || (g_dragModule == m && g_dragging);
            if (sel) {
                dl->AddRect(ImVec2(lay.bg.x0 - 3.0f, lay.bg.y0 - 3.0f), ImVec2(lay.bg.x1 + 3.0f, lay.bg.y1 + 3.0f),
                            theme::Magenta, lay.radius + 4.0f, 0, 2.2f);
                dl->AddRectFilled(ImVec2(lay.bg.x0 - 8.0f, lay.bg.y0 - 8.0f), ImVec2(lay.bg.x1 + 8.0f, lay.bg.y1 + 8.0f),
                                  IM_COL32(242, 72, 152, 20), lay.radius + 8.0f);
            } else {
                dl->AddRect(ImVec2(lay.bg.x0, lay.bg.y0), ImVec2(lay.bg.x1, lay.bg.y1), IM_COL32(255, 255, 255, 60),
                            lay.radius, 0, 1.2f);
            }
            if (hidden) {
                float fs = 12.0f * theme::k;
                const char* tag = "HIDDEN";
                ImVec2 ts = hud::textSize(tag, fs, true);
                dl->AddRectFilled(ImVec2(lay.bg.x1 - ts.x - 10.0f * theme::k, lay.bg.y0),
                                  ImVec2(lay.bg.x1, lay.bg.y0 + ts.y + 4.0f * theme::k), IM_COL32(255, 190, 90, 220),
                                  lay.radius * 0.5f);
                dl->AddText(theme::fontBold ? theme::fontBold : theme::fontRegular, fs,
                            ImVec2(lay.bg.x1 - ts.x - 5.0f * theme::k, lay.bg.y0 + 2.0f * theme::k), IM_COL32(30, 20, 10, 255), tag);
            }
        }

        // Magnetic guide lines (drawn on top of widgets).
        if (g_guideX >= 0.0f) dl->AddLine(ImVec2(g_guideX, 0), ImVec2(g_guideX, H), theme::alpha(theme::Good, 0.85f), 2.0f);
        if (g_guideY >= 0.0f) dl->AddLine(ImVec2(0, g_guideY), ImVec2(W, g_guideY), theme::alpha(theme::Good, 0.85f), 2.0f);

        if (mods.empty() || g_selected == nullptr) {
            // The selected module may have been disabled from the ClickGUI; keep the pointer only
            // if it still exists in the registry.
            if (g_selected) {
                bool found = false;
                for (const auto& up : mods) if (up.get() == g_selected && up->enabled) { found = true; break; }
                if (!found) g_selected = nullptr;
            }
        }
    } else {
        for (const auto& up : ModuleManager::get().modules()) {
            Module* m = up.get();
            if (!m->enabled || !m->isHudModule()) continue;
            if (m->hud.hiddenInEditor) continue;
            HudLayout lay = computeLayout(m, width, height, false);
            if (!lay.valid) continue;
            HudPaint paint;
            paintWidget(dl, m, lay, paint, 1.0f, timeSeconds, false);
        }
        // Touch quick buttons (modules with touchButton enabled).
        drawQuickButtons(dl, width, height, timeSeconds);
    }

    dl->PopClipRect();
}

void HudEditor::drawChrome(int width, int height) {
    Rect cr = chromeRect(width, height);
    const float pad = 18.0f * theme::k;
    ImGui::SetNextWindowPos(ImVec2(cr.x0, cr.y0));
    ImGui::SetNextWindowSize(ImVec2(cr.w(), cr.h()));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad, 14.0f * theme::k));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12.0f * theme::k, 8.0f * theme::k));
    ImGui::Begin("##hud_editor_inspector", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoNav |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // Pill background with glass top highlight and gradient border.
    dl->AddRectFilled(ImVec2(cr.x0 + 2, cr.y0 + 5), ImVec2(cr.x1 + 2, cr.y1 + 5), IM_COL32(0, 0, 0, 110), 22.0f * theme::k);
    dl->AddRectFilled(ImVec2(cr.x0, cr.y0), ImVec2(cr.x1, cr.y1), IM_COL32(22, 18, 34, 244), 22.0f * theme::k);
    theme::brandGradientOutline(dl, ImVec2(cr.x0, cr.y0), ImVec2(cr.x1, cr.y1), 22.0f * theme::k, 1.6f);

    ImGui::PushFont(theme::fontBold);
    if (g_selected) {
        ImGui::TextUnformatted(g_selected->name().c_str());
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(169 / 255.0f, 162 / 255.0f, 190 / 255.0f, 1.0f));
        ImGui::Text("|  %s", anchorName(g_selected->hud.anchor));
        ImGui::PopStyleColor();
    } else {
        ImGui::TextUnformatted("Tap a HUD widget to edit it");
    }
    ImGui::PopFont();

    // Row 2: controls.
    float controlW = (cr.w() - pad * 2.0f);
    const float btnW = 112.0f * theme::k;
    const float btnGap = 8.0f * theme::k;

    if (g_selected) {
        Module* m = g_selected;
        // Right-aligned buttons first so sliders can use the remaining width.
        ImGui::SameLine();
        float cursorX = cr.x1 - pad - btnW * 3.0f - btnGap * 2.0f;
        ImGui::SetCursorPosX(cursorX - cr.x0);
        float sliderW = std::max(90.0f * theme::k, (cursorX - pad - cr.x0) * 0.5f - 10.0f * theme::k);

        ImGui::SetNextItemWidth(sliderW);
        float scale = std::clamp(m->hud.scale, 0.5f, 2.5f);
        if (ImGui::SliderFloat("##scale", &scale, 0.5f, 2.5f, "Scale %.2fx")) {
            m->hud.scale = scale;
            ModuleManager::get().saveActive();
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(sliderW);
        float opacity = std::clamp(m->hud.opacity, 0.0f, 1.0f);
        if (ImGui::SliderFloat("##opacity", &opacity, 0.0f, 1.0f, "Opacity %.2f")) {
            m->hud.opacity = opacity;
            ModuleManager::get().saveActive();
        }

        ImGui::SameLine(0, btnGap);
        if (ImGui::Button("Reset Pos", ImVec2(btnW, 0))) {
            m->hud.anchor = 0;
            m->hud.x = 24.0f;
            m->hud.y = 24.0f;
            g_dragging = false;
            ModuleManager::get().saveActive();
        }
        ImGui::SameLine(0, btnGap);
        if (ImGui::Button(m->hud.hiddenInEditor ? "Show" : "Hide", ImVec2(btnW, 0))) {
            m->hud.hiddenInEditor = !m->hud.hiddenInEditor;
            ModuleManager::get().saveActive();
        }
        ImGui::SameLine(0, btnGap);
        if (ImGui::Button("Done", ImVec2(btnW, 0))) {
            g_rt.hudEditorOpen.store(false);
            g_dragging = false;
            g_selected = nullptr;
            ModuleManager::get().saveActive();
        }
    } else {
        ImGui::SetCursorPosX(cr.w() - pad - btnW - (cr.x1 - cr.w() - cr.x0));
        if (ImGui::Button("Done", ImVec2(btnW, 0))) {
            g_rt.hudEditorOpen.store(false);
            g_dragging = false;
            ModuleManager::get().saveActive();
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}

} // namespace skynox::ui

namespace skynox::ui {

bool hitTestQuickButton(float x, float y) {
    std::lock_guard<std::mutex> lock(g_quickMutex);
    for (const auto& qb : g_quickRects) {
        // Generous touch radius (12 px) around the circle.
        const float cx = (qb.rect.x0 + qb.rect.x1) * 0.5f, cy = (qb.rect.y0 + qb.rect.y1) * 0.5f;
        const float r = qb.rect.w() * 0.5f + 12.0f;
        const float dx = x - cx, dy = y - cy;
        if (dx * dx + dy * dy <= r * r && qb.module) {
            g_pendingToggles.push_back(qb.module->id());
            return true;
        }
    }
    return false;
}

} // namespace skynox::ui
