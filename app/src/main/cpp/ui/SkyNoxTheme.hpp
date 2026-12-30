#pragma once

#include "imgui.h"

namespace skynox::theme {

// Brand palette (kept in sync with ui/theme/Theme.kt in the launcher).
inline constexpr ImU32 Crimson = IM_COL32(255, 96, 108, 255);
inline constexpr ImU32 Magenta = IM_COL32(242, 72, 152, 255);
inline constexpr ImU32 Purple = IM_COL32(178, 82, 255, 255);
inline constexpr ImU32 Bg = IM_COL32(11, 10, 16, 255);
inline constexpr ImU32 Surface = IM_COL32(19, 17, 28, 255);
inline constexpr ImU32 Elevated = IM_COL32(30, 25, 46, 235);
inline constexpr ImU32 TextPrimary = IM_COL32(248, 247, 252, 255);
inline constexpr ImU32 TextSecondary = IM_COL32(169, 162, 190, 255);
inline constexpr ImU32 TextMuted = IM_COL32(108, 102, 130, 255);
inline constexpr ImU32 Stroke = IM_COL32(255, 255, 255, 20);
inline constexpr ImU32 Good = IM_COL32(96, 230, 160, 255);
inline constexpr ImU32 Warn = IM_COL32(255, 190, 90, 255);
inline constexpr ImU32 Bad = IM_COL32(255, 96, 108, 255);
inline constexpr ImU32 Glass = IM_COL32(22, 18, 34, 220);
inline constexpr ImU32 CardBg = IM_COL32(24, 21, 36, 235);
inline constexpr ImU32 CardHover = IM_COL32(34, 29, 52, 240);

// Set by ImGuiRenderer once fonts are loaded. All UI metrics derive from baseFontPx so the whole
// in-game interface scales with the framebuffer resolution.
extern ImFont* fontRegular;
extern ImFont* fontBold;
extern float baseFontPx; // px size the fonts were rasterised at
extern float k;          // layout unit: baseFontPx / 22.0f

void applyStyle();

inline ImU32 alpha(ImU32 c, float a) {
    int ia = static_cast<int>(((c >> 24) & 0xFF) * a + 0.5f);
    if (ia < 0) ia = 0;
    if (ia > 255) ia = 255;
    return (c & 0x00FFFFFF) | (static_cast<ImU32>(ia) << 24);
}

ImU32 lerpColor(ImU32 a, ImU32 b, float t);
ImU32 gradientAt(float t);

// Filled rectangle interpolating c0 -> c1. horizontal by default, vertical when requested.
void gradientRect(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 c0, ImU32 c1, float rounding = 0.0f, bool vertical = false);
// Brand three-stop gradient (crimson -> magenta -> purple).
void brandGradientRect(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding = 0.0f, bool vertical = false);
// Rounded outline with the brand gradient.
void brandGradientOutline(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, float thickness);
// Text painted with a left-to-right gradient across its glyphs.
void gradientText(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, const char* text, ImU32 c0, ImU32 c1, ImVec2 clipMin, ImVec2 clipMax);
// Glass card; when active draws a magenta border and optional outer glow.
void card(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, bool active, bool hovered = false, float glow = 0.0f);
void tooltip(const char* text);

} // namespace skynox::theme
