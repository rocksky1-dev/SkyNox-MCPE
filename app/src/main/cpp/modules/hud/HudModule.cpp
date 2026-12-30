#include "modules/hud/HudModule.hpp"

#include <cmath>
#include <cstdio>

namespace skynox::hud {

ImFont* g_font = nullptr;
ImFont* g_fontBold = nullptr;
bool textShadow = true;
bool chroma = false;

float fontPx(float scale) {
    return (g_font ? g_font->FontSize : 18.0f) * scale;
}

float boldPx(float scale) {
    return (g_fontBold ? g_fontBold->FontSize : 18.0f) * scale;
}

float rowHeight(float scale) {
    return (g_font ? g_font->FontSize : 18.0f) * 1.36f * scale;
}

ImVec2 textSize(const std::string& s, float fontSize, bool bold) {
    ImFont* font = bold ? g_fontBold : g_font;
    if (!font) font = ImGui::GetFont();
    if (!font) return ImVec2(static_cast<float>(s.size()) * fontSize * 0.55f, fontSize);
    return font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, s.c_str());
}

float text(ImDrawList* dl, ImVec2 pos, const std::string& s, float fontSize, ImU32 col, bool shadow, bool bold) {
    ImFont* font = bold ? g_fontBold : g_font;
    if (!font) font = ImGui::GetFont();
    if (shadow) {
        ImU32 sc = IM_COL32(0, 0, 0, static_cast<int>((col >> 24) * 0.55f));
        dl->AddText(font, fontSize, ImVec2(pos.x + fontSize * 0.07f, pos.y + fontSize * 0.08f), sc, s.c_str());
    }
    dl->AddText(font, fontSize, pos, col, s.c_str());
    return textSize(s, fontSize, bold).x;
}

ImU32 withAlpha(ImU32 col, float alpha) {
    int a = static_cast<int>(((col >> 24) & 0xFF) * alpha);
    if (a < 0) a = 0;
    if (a > 255) a = 255;
    return (col & 0x00FFFFFF) | (static_cast<ImU32>(a) << 24);
}

ImU32 animatedAccent(const HudPaint& paint, float timeSeconds, float offset) {
    float h = fmodf(timeSeconds * 0.11f + offset, 1.0f);
    if (h < 0.0f) h += 1.0f;
    // Sweep from the SkyNox crimson/magenta through purple and back.
    ImVec4 c = ImColor::HSV(0.93f - 0.19f * (0.5f - 0.5f * cosf(h * 6.2831853f)), 0.82f, 1.0f);
    ImU32 col = ImGui::ColorConvertFloat4ToU32(c);
    return col;
}

std::string formatTime(int totalSeconds) {
    if (totalSeconds < 0) totalSeconds = 0;
    int h = totalSeconds / 3600;
    int m = (totalSeconds % 3600) / 60;
    int s = totalSeconds % 60;
    char buf[32];
    if (h > 0) snprintf(buf, sizeof(buf), "%d:%02d:%02d", h, m, s);
    else snprintf(buf, sizeof(buf), "%02d:%02d", m, s);
    return buf;
}

} // namespace skynox::hud
