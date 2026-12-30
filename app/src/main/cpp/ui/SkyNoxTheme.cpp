#include "ui/SkyNoxTheme.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace skynox::theme {

ImFont* fontRegular = nullptr;
ImFont* fontBold = nullptr;
float baseFontPx = 22.0f;
float k = 1.0f;

void applyStyle() {
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowRounding = 14.0f * k;
    st.ChildRounding = 12.0f * k;
    st.FrameRounding = 8.0f * k;
    st.PopupRounding = 10.0f * k;
    st.ScrollbarRounding = 8.0f * k;
    st.GrabRounding = 8.0f * k;
    st.WindowBorderSize = 0.0f;
    st.ChildBorderSize = 0.0f;
    st.FrameBorderSize = 0.0f;
    st.WindowPadding = ImVec2(0, 0);
    st.FramePadding = ImVec2(10.0f * k, 7.0f * k);
    st.ItemSpacing = ImVec2(8.0f * k, 8.0f * k);
    st.ItemInnerSpacing = ImVec2(6.0f * k, 6.0f * k);
    st.ScrollbarSize = 6.0f * k;
    st.GrabMinSize = 10.0f * k;
    st.IndentSpacing = 14.0f * k;
    st.DisabledAlpha = 0.5f;

    ImVec4* c = st.Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_PopupBg] = ImVec4(22 / 255.0f, 18 / 255.0f, 34 / 255.0f, 0.98f);
    c[ImGuiCol_Border] = ImVec4(1, 1, 1, 0.08f);
    c[ImGuiCol_Text] = ImVec4(248 / 255.0f, 247 / 255.0f, 252 / 255.0f, 1.0f);
    c[ImGuiCol_TextDisabled] = ImVec4(108 / 255.0f, 102 / 255.0f, 130 / 255.0f, 1.0f);
    c[ImGuiCol_FrameBg] = ImVec4(30 / 255.0f, 25 / 255.0f, 46 / 255.0f, 0.92f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(42 / 255.0f, 34 / 255.0f, 62 / 255.0f, 0.95f);
    c[ImGuiCol_FrameBgActive] = ImVec4(52 / 255.0f, 40 / 255.0f, 78 / 255.0f, 0.98f);
    c[ImGuiCol_Button] = ImVec4(30 / 255.0f, 25 / 255.0f, 46 / 255.0f, 0.95f);
    c[ImGuiCol_ButtonHovered] = ImVec4(242 / 255.0f, 72 / 255.0f, 152 / 255.0f, 0.35f);
    c[ImGuiCol_ButtonActive] = ImVec4(242 / 255.0f, 72 / 255.0f, 152 / 255.0f, 0.55f);
    c[ImGuiCol_CheckMark] = ImVec4(242 / 255.0f, 72 / 255.0f, 152 / 255.0f, 1.0f);
    c[ImGuiCol_SliderGrab] = ImVec4(242 / 255.0f, 72 / 255.0f, 152 / 255.0f, 1.0f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(255 / 255.0f, 96 / 255.0f, 108 / 255.0f, 1.0f);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab] = ImVec4(1, 1, 1, 0.16f);
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(242 / 255.0f, 72 / 255.0f, 152 / 255.0f, 0.6f);
    c[ImGuiCol_ScrollbarGrabActive] = ImVec4(255 / 255.0f, 96 / 255.0f, 108 / 255.0f, 0.9f);
    c[ImGuiCol_TextSelectedBg] = ImVec4(242 / 255.0f, 72 / 255.0f, 152 / 255.0f, 0.35f);
    c[ImGuiCol_Separator] = ImVec4(1, 1, 1, 0.08f);
    c[ImGuiCol_NavCursor] = ImVec4(242 / 255.0f, 72 / 255.0f, 152 / 255.0f, 0.8f);
}

ImU32 lerpColor(ImU32 a, ImU32 b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    int ar = (a >> 0) & 0xFF, ag = (a >> 8) & 0xFF, ab = (a >> 16) & 0xFF, aa = (a >> 24) & 0xFF;
    int br = (b >> 0) & 0xFF, bg = (b >> 8) & 0xFF, bb = (b >> 16) & 0xFF, ba = (b >> 24) & 0xFF;
    int r = static_cast<int>(ar + (br - ar) * t + 0.5f);
    int g = static_cast<int>(ag + (bg - ag) * t + 0.5f);
    int bl = static_cast<int>(ab + (bb - ab) * t + 0.5f);
    int al = static_cast<int>(aa + (ba - aa) * t + 0.5f);
    return IM_COL32(r, g, bl, al);
}

ImU32 gradientAt(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    if (t < 0.5f) return lerpColor(Crimson, Magenta, t * 2.0f);
    return lerpColor(Magenta, Purple, (t - 0.5f) * 2.0f);
}

void gradientRect(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 c0, ImU32 c1, float rounding, bool vertical) {
    auto fill = [&](ImVec2 p0, ImVec2 p1) {
        if (vertical) dl->AddRectFilledMultiColor(p0, p1, c0, c0, c1, c1);
        else dl->AddRectFilledMultiColor(p0, p1, c0, c1, c1, c0);
    };
    if (rounding <= 0.5f) {
        fill(a, b);
        return;
    }
    // ImDrawList gradients have no per-vertex rounding: paint a rounded mid-tone base, then the
    // gradient inside the safe inner rectangle so the corners stay anti-aliased.
    float r = std::min(rounding, std::min((b.x - a.x) * 0.5f, (b.y - a.y) * 0.5f));
    dl->AddRectFilled(a, b, lerpColor(c0, c1, 0.5f), r);
    if (vertical) {
        fill(ImVec2(a.x, a.y + r), ImVec2(b.x, b.y - r));
        dl->AddRectFilledMultiColor(ImVec2(a.x + r, a.y), ImVec2(b.x - r, a.y + r), c0, c0, lerpColor(c0, c1, 0.25f), lerpColor(c0, c1, 0.25f));
        dl->AddRectFilledMultiColor(ImVec2(a.x + r, b.y - r), ImVec2(b.x - r, b.y), lerpColor(c0, c1, 0.75f), lerpColor(c0, c1, 0.75f), c1, c1);
    } else {
        fill(ImVec2(a.x + r, a.y), ImVec2(b.x - r, b.y));
        dl->AddRectFilledMultiColor(ImVec2(a.x, a.y + r), ImVec2(a.x + r, b.y - r), c0, lerpColor(c0, c1, 0.25f), lerpColor(c0, c1, 0.25f), c0);
        dl->AddRectFilledMultiColor(ImVec2(b.x - r, a.y + r), ImVec2(b.x, b.y - r), lerpColor(c0, c1, 0.75f), c1, c1, lerpColor(c0, c1, 0.75f));
    }
}

void brandGradientRect(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, bool vertical) {
    ImVec2 mid(a.x + (b.x - a.x) * 0.5f, a.y + (b.y - a.y) * 0.5f);
    if (!vertical) {
        dl->AddRectFilledMultiColor(a, ImVec2(mid.x, b.y), Crimson, Magenta, Magenta, Crimson);
        dl->AddRectFilledMultiColor(ImVec2(mid.x, a.y), b, Magenta, Purple, Purple, Magenta);
    } else {
        dl->AddRectFilledMultiColor(a, ImVec2(b.x, mid.y), Crimson, Crimson, Magenta, Magenta);
        dl->AddRectFilledMultiColor(ImVec2(a.x, mid.y), b, Magenta, Magenta, Purple, Purple);
    }
    if (rounding > 0.5f) {
        dl->AddRect(a, b, alpha(lerpColor(Magenta, Purple, 0.5f), 0.9f), rounding, 0, 1.0f);
    }
}

void brandGradientOutline(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, float thickness) {
    // Approximate the gradient stroke by splitting the outline into two halves.
    ImVec2 mid((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
    dl->PushClipRect(a, ImVec2(mid.x + thickness, b.y + thickness), false);
    dl->AddRect(a, b, Crimson, rounding, 0, thickness);
    dl->PopClipRect();
    dl->PushClipRect(ImVec2(mid.x - thickness, a.y - thickness), b, false);
    dl->AddRect(a, b, Purple, rounding, 0, thickness);
    dl->PopClipRect();
    // Soft overlap on the centre seam.
    dl->AddLine(ImVec2(mid.x, a.y), ImVec2(mid.x, a.y), Magenta, 0.0f);
}

void gradientText(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, const char* text, ImU32 c0, ImU32 c1, ImVec2 clipMin, ImVec2 clipMax) {
    if (!font || !text || !*text) return;
    ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
    const int slices = 24;
    float total = std::max(1.0f, ts.x);
    for (int i = 0; i < slices; ++i) {
        float t0 = static_cast<float>(i) / slices;
        float t1 = static_cast<float>(i + 1) / slices;
        float x0 = pos.x + total * t0;
        float x1 = pos.x + total * t1 + 0.5f;
        ImVec2 cmin(std::max(clipMin.x, x0), std::max(clipMin.y, pos.y - size * 0.3f));
        ImVec2 cmax(std::min(clipMax.x, x1), std::min(clipMax.y, pos.y + size * 1.4f));
        if (cmin.x >= cmax.x || cmin.y >= cmax.y) continue;
        dl->PushClipRect(cmin, cmax, true);
        dl->AddText(font, size, pos, lerpColor(c0, c1, (t0 + t1) * 0.5f), text);
        dl->PopClipRect();
    }
}

void card(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, bool active, bool hovered, float glow) {
    if (glow > 0.01f) {
        float g = 5.0f * k * glow;
        dl->AddRectFilled(ImVec2(a.x - g, a.y - g), ImVec2(b.x + g, b.y + g), alpha(Magenta, 0.10f * glow), rounding + g);
    }
    dl->AddRectFilled(a, b, hovered ? CardHover : CardBg, rounding);
    dl->AddRectFilled(a, ImVec2(a.x + (b.x - a.x) * 0.55f, a.y + (b.y - a.y) * 0.45f), IM_COL32(255, 255, 255, 5), rounding);
    if (active) {
        dl->AddRect(a, b, Magenta, rounding, 0, 1.6f * k);
    } else {
        dl->AddRect(a, b, hovered ? IM_COL32(255, 255, 255, 40) : Stroke, rounding, 0, 1.0f * k);
    }
}

void tooltip(const char* text) {
    if (text && *text && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 18.0f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

} // namespace skynox::theme
