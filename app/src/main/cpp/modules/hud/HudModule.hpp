#pragma once

#include "imgui.h"
#include "modules/Module.hpp"

namespace skynox {

struct HudPaint {
    ImU32 text = IM_COL32(248, 247, 252, 255);
    ImU32 accent = IM_COL32(242, 72, 152, 255);
    ImU32 accent2 = IM_COL32(178, 82, 255, 255);
    ImU32 dim = IM_COL32(169, 162, 190, 255);
    ImU32 good = IM_COL32(96, 230, 160, 255);
    ImU32 warn = IM_COL32(255, 190, 90, 255);
    ImU32 bad = IM_COL32(255, 96, 108, 255);
    ImU32 bar = IM_COL32(255, 255, 255, 46);
};

// Base class for HUD widgets. The renderer handles background, border, scaling, chroma, anchors
// and drag & drop in the HUD editor; subclasses only measure and draw their content.
class HudModule : public Module {
public:
    bool isHudModule() const override { return true; }

    // Content size in framebuffer pixels at the given scale.
    virtual ImVec2 measure(float scale) = 0;
    // Draw content at pos (top-left of content). Coordinates are framebuffer pixels.
    virtual void draw(ImDrawList* dl, ImVec2 pos, float scale, const HudPaint& paint) = 0;
    // False when the underlying game/platform value is not available yet.
    virtual bool hasData() const { return true; }
    // Shown in the editor instead of the widget when hasData() is false.
    virtual const char* waitingLabel() const { return "Waiting for data"; }
};

namespace hud {

extern ImFont* g_font;      // regular HUD font (Inter)
extern ImFont* g_fontBold;  // bold HUD font
// Per-widget paint flags applied by the HUD renderer before calling HudModule::draw.
extern bool textShadow;
extern bool chroma;

float fontPx(float scale);
float boldPx(float scale);
float rowHeight(float scale);
ImVec2 textSize(const std::string& s, float fontSize, bool bold = false);
// Returns the advance width.
float text(ImDrawList* dl, ImVec2 pos, const std::string& s, float fontSize, ImU32 col, bool shadow, bool bold = false);
// Animated magenta-purple or hue-cycling accent colour.
ImU32 animatedAccent(const HudPaint& paint, float timeSeconds, float offset = 0.0f);
ImU32 withAlpha(ImU32 col, float alpha);
std::string formatTime(int totalSeconds);

} // namespace hud
} // namespace skynox
