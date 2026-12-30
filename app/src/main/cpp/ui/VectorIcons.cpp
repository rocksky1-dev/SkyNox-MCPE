#include "ui/VectorIcons.hpp"

#include <algorithm>
#include <cmath>

namespace skynox::icons {
namespace {

struct Pen {
    ImDrawList* dl;
    ImVec2 c;
    float half;
    ImU32 col;
    float th;

    ImVec2 p(float x, float y) const { return ImVec2(c.x + x * half, c.y + y * half); }
    void line(float x0, float y0, float x1, float y1) const { dl->AddLine(p(x0, y0), p(x1, y1), col, th); }
    void rect(float x0, float y0, float x1, float y1, float r = 0.0f) const {
        dl->AddRect(p(x0, y0), p(x1, y1), col, r * half, 0, th);
    }
    void rectFilled(float x0, float y0, float x1, float y1, float r = 0.0f) const {
        dl->AddRectFilled(p(x0, y0), p(x1, y1), col, r * half);
    }
    void circle(float x, float y, float r, int seg = 20) const { dl->AddCircle(p(x, y), r * half, col, seg, th); }
    void circleFilled(float x, float y, float r, int seg = 20) const { dl->AddCircleFilled(p(x, y), r * half, col, seg); }
    void arc(float x, float y, float r, float a0, float a1, int seg = 16) const {
        dl->PathArcTo(p(x, y), r * half, a0, a1, seg);
        dl->PathStroke(col, 0, th);
    }
    void tri(float x0, float y0, float x1, float y1, float x2, float y2) const {
        dl->AddTriangleFilled(p(x0, y0), p(x1, y1), p(x2, y2), col);
    }
    void poly3(float x0, float y0, float x1, float y1, float x2, float y2) const {
        ImVec2 pts[3] = {p(x0, y0), p(x1, y1), p(x2, y2)};
        dl->AddPolyline(pts, 3, col, 0, th);
    }
};

} // namespace

void draw(ImDrawList* dl, Icon icon, ImVec2 center, float size, ImU32 col, float thickness) {
    if (!dl) return;
    float th = thickness > 0.0f ? thickness : std::max(1.4f, size * 0.095f);
    Pen g{dl, center, size * 0.5f, col, th};

    switch (icon) {
        case Icon::Grid:
            g.rect(-0.78f, -0.78f, -0.16f, -0.16f, 0.12f);
            g.rect(0.16f, -0.78f, 0.78f, -0.16f, 0.12f);
            g.rect(-0.78f, 0.16f, -0.16f, 0.78f, 0.12f);
            g.rect(0.16f, 0.16f, 0.78f, 0.78f, 0.12f);
            break;
        case Icon::Eye:
            dl->PathLineTo(g.p(-0.86f, 0.0f));
            dl->PathBezierCubicCurveTo(g.p(-0.42f, -0.72f), g.p(0.42f, -0.72f), g.p(0.86f, 0.0f), 16);
            dl->PathBezierCubicCurveTo(g.p(0.42f, 0.72f), g.p(-0.42f, 0.72f), g.p(-0.86f, 0.0f), 16);
            dl->PathStroke(col, 0, th);
            g.circle(0.0f, 0.0f, 0.26f);
            g.circleFilled(0.0f, 0.0f, 0.09f);
            break;
        case Icon::Layout:
            g.rect(-0.82f, -0.78f, 0.82f, 0.78f, 0.16f);
            g.line(-0.82f, -0.30f, 0.82f, -0.30f);
            g.line(0.12f, -0.30f, 0.12f, 0.78f);
            break;
        case Icon::Bolt:
            g.tri(0.16f, -0.90f, -0.56f, 0.10f, 0.04f, 0.10f);
            g.tri(0.04f, 0.10f, 0.56f, -0.10f, 0.16f, 0.90f);
            g.tri(-0.56f, 0.10f, 0.56f, -0.10f, 0.16f, 0.90f);
            break;
        case Icon::Sword:
            g.line(-0.20f, 0.20f, 0.78f, -0.78f);
            g.line(-0.34f, 0.02f, 0.02f, 0.34f);
            g.line(-0.78f, 0.78f, -0.34f, 0.34f);
            g.line(-0.86f, 0.52f, -0.52f, 0.86f);
            break;
        case Icon::Wrench:
            dl->PathArcTo(g.p(0.42f, -0.42f), 0.36f * g.half, 3.55f, 5.9f, 16);
            dl->PathStroke(col, 0, th);
            g.line(-0.08f, 0.08f, -0.76f, 0.76f);
            g.line(-0.24f, 0.60f, -0.60f, 0.24f);
            break;
        case Icon::Layers:
            g.poly3(-0.84f, -0.16f, 0.0f, -0.74f, 0.84f, -0.16f);
            g.poly3(-0.84f, 0.20f, 0.0f, 0.72f, 0.84f, 0.20f);
            g.line(-0.50f, 0.46f, 0.0f, 0.86f);
            g.line(0.0f, 0.86f, 0.50f, 0.46f);
            break;
        case Icon::Gear: {
            g.circle(0.0f, 0.0f, 0.34f);
            g.circle(0.0f, 0.0f, 0.10f);
            for (int i = 0; i < 8; ++i) {
                float a = i * 0.785398f;
                g.line(cosf(a) * 0.50f, sinf(a) * 0.50f, cosf(a) * 0.80f, sinf(a) * 0.80f);
            }
            break;
        }
        case Icon::Search:
            g.circle(-0.16f, -0.16f, 0.50f);
            g.line(0.24f, 0.24f, 0.78f, 0.78f);
            break;
        case Icon::Close:
            g.line(-0.62f, -0.62f, 0.62f, 0.62f);
            g.line(-0.62f, 0.62f, 0.62f, -0.62f);
            break;
        case Icon::Edit:
            g.poly3(-0.66f, 0.30f, 0.50f, -0.78f, 0.78f, -0.50f);
            g.line(0.78f, -0.50f, 0.06f, 0.22f);
            g.line(-0.66f, 0.30f, -0.80f, 0.80f);
            g.line(-0.80f, 0.80f, -0.28f, 0.68f);
            break;
        case Icon::Plus:
            g.line(0.0f, -0.65f, 0.0f, 0.65f);
            g.line(-0.65f, 0.0f, 0.65f, 0.0f);
            break;
        case Icon::Check:
            g.line(-0.66f, 0.04f, -0.20f, 0.50f);
            g.line(-0.20f, 0.50f, 0.70f, -0.50f);
            break;
        case Icon::Trash:
            g.line(-0.74f, -0.52f, 0.74f, -0.52f);
            g.rect(-0.48f, -0.52f, 0.48f, 0.76f, 0.10f);
            g.line(-0.24f, -0.52f, -0.16f, -0.82f);
            g.line(-0.16f, -0.82f, 0.16f, -0.82f);
            g.line(0.16f, -0.82f, 0.24f, -0.52f);
            g.line(-0.16f, -0.20f, -0.16f, 0.46f);
            g.line(0.16f, -0.20f, 0.16f, 0.46f);
            break;
        case Icon::Reset:
            g.arc(0.0f, 0.04f, 0.66f, -2.6f, 1.6f, 22);
            g.tri(-0.12f, -0.92f, 0.34f, -0.62f, -0.18f, -0.42f);
            break;
        case Icon::Play:
            g.tri(-0.48f, -0.72f, -0.48f, 0.72f, 0.74f, 0.0f);
            break;
        case Icon::Copy:
            g.rect(-0.78f, -0.78f, 0.28f, 0.28f, 0.12f);
            g.rect(-0.28f, -0.28f, 0.78f, 0.78f, 0.12f);
            break;
        case Icon::Folder:
            g.poly3(-0.84f, -0.50f, -0.22f, -0.50f, -0.04f, -0.28f);
            g.line(-0.04f, -0.28f, 0.84f, -0.28f);
            g.rect(-0.84f, -0.60f, 0.84f, 0.66f, 0.14f);
            break;
        case Icon::Note:
            g.rect(-0.66f, -0.82f, 0.66f, 0.82f, 0.14f);
            g.line(-0.36f, -0.34f, 0.36f, -0.34f);
            g.line(-0.36f, 0.02f, 0.36f, 0.02f);
            g.line(-0.36f, 0.38f, 0.10f, 0.38f);
            break;
        case Icon::Calc:
            g.rect(-0.66f, -0.82f, 0.66f, 0.82f, 0.14f);
            g.rect(-0.42f, -0.58f, 0.42f, -0.30f, 0.06f);
            g.rectFilled(-0.40f, -0.02f, -0.16f, 0.22f, 0.06f);
            g.rectFilled(-0.04f, -0.02f, 0.20f, 0.22f, 0.06f);
            g.rectFilled(0.32f, -0.02f, 0.48f, 0.22f, 0.06f);
            g.rectFilled(-0.40f, 0.36f, -0.16f, 0.60f, 0.06f);
            g.rectFilled(-0.04f, 0.36f, 0.20f, 0.60f, 0.06f);
            g.rectFilled(0.32f, 0.36f, 0.48f, 0.60f, 0.06f);
            break;
        case Icon::Logo: {
            // SkyNox mark: a tilted diamond split by a diagonal slash, echoing the launcher icon.
            dl->AddQuadFilled(g.p(0.0f, -0.90f), g.p(0.86f, 0.0f), g.p(0.0f, 0.90f), g.p(-0.86f, 0.0f), col);
            dl->AddQuadFilled(g.p(0.0f, -0.48f), g.p(0.46f, 0.0f), g.p(0.0f, 0.48f), g.p(-0.46f, 0.0f), IM_COL32(0, 0, 0, 0));
            g.line(-0.52f, 0.36f, 0.52f, -0.36f);
            break;
        }
        case Icon::Key:
            g.circle(-0.48f, -0.26f, 0.30f);
            g.line(-0.26f, -0.04f, 0.76f, 0.74f);
            g.line(0.44f, 0.48f, 0.24f, 0.70f);
            g.line(0.64f, 0.62f, 0.46f, 0.82f);
            break;
        case Icon::Touch:
            g.circle(0.0f, -0.44f, 0.20f);
            g.line(-0.20f, -0.12f, -0.20f, 0.62f);
            g.line(0.20f, -0.12f, 0.20f, 0.62f);
            g.line(-0.20f, 0.62f, 0.20f, 0.62f);
            g.line(-0.54f, -0.40f, -0.84f, -0.64f);
            g.line(0.54f, -0.40f, 0.84f, -0.64f);
            g.line(-0.54f, 0.10f, -0.84f, 0.10f);
            g.line(0.54f, 0.10f, 0.84f, 0.10f);
            break;
        case Icon::Image:
            g.rect(-0.82f, -0.66f, 0.82f, 0.66f, 0.16f);
            g.circleFilled(-0.36f, -0.26f, 0.12f);
            g.poly3(-0.70f, 0.48f, -0.14f, -0.10f, 0.20f, 0.24f);
            g.poly3(0.20f, 0.24f, 0.44f, 0.0f, 0.74f, 0.44f);
            break;
        case Icon::Info:
            g.circle(0.0f, 0.0f, 0.78f);
            g.line(0.0f, -0.08f, 0.0f, 0.44f);
            g.circleFilled(0.0f, -0.40f, 0.08f);
            break;
        case Icon::Target:
            g.circle(0.0f, 0.0f, 0.72f);
            g.line(-0.88f, 0.0f, -0.42f, 0.0f);
            g.line(0.42f, 0.0f, 0.88f, 0.0f);
            g.line(0.0f, -0.88f, 0.0f, -0.42f);
            g.line(0.0f, 0.42f, 0.0f, 0.88f);
            g.circleFilled(0.0f, 0.0f, 0.10f);
            break;
        case Icon::Save:
            g.rect(-0.74f, -0.74f, 0.74f, 0.74f, 0.14f);
            g.rect(-0.38f, -0.74f, 0.30f, -0.26f, 0.04f);
            g.rect(-0.42f, 0.10f, 0.42f, 0.74f, 0.08f);
            break;
        case Icon::Import:
            g.line(0.0f, -0.78f, 0.0f, 0.20f);
            g.line(-0.38f, -0.16f, 0.0f, 0.24f);
            g.line(0.0f, 0.24f, 0.38f, -0.16f);
            g.poly3(-0.74f, 0.20f, -0.74f, 0.72f, 0.74f, 0.72f);
            g.line(0.74f, 0.72f, 0.74f, 0.20f);
            break;
        case Icon::Export:
            g.line(0.0f, 0.30f, 0.0f, -0.72f);
            g.line(-0.38f, -0.34f, 0.0f, -0.76f);
            g.line(0.0f, -0.76f, 0.38f, -0.34f);
            g.poly3(-0.74f, -0.16f, -0.74f, 0.72f, 0.74f, 0.72f);
            g.line(0.74f, 0.72f, 0.74f, -0.16f);
            break;
        case Icon::Power:
            g.arc(0.0f, 0.10f, 0.62f, -1.05f, 4.19f, 22);
            g.line(0.0f, -0.80f, 0.0f, -0.08f);
            break;
        case Icon::ChevronDown:
            g.line(-0.52f, -0.24f, 0.0f, 0.28f);
            g.line(0.0f, 0.28f, 0.52f, -0.24f);
            break;
        case Icon::ChevronRight:
            g.line(-0.24f, -0.52f, 0.28f, 0.0f);
            g.line(0.28f, 0.0f, -0.24f, 0.52f);
            break;
        case Icon::Shield:
            g.poly3(-0.66f, -0.60f, 0.0f, -0.84f, 0.66f, -0.60f);
            g.line(-0.66f, -0.60f, -0.66f, 0.05f);
            g.line(0.66f, -0.60f, 0.66f, 0.05f);
            g.poly3(-0.66f, 0.05f, 0.0f, 0.86f, 0.66f, 0.05f);
            g.line(-0.66f, 0.05f, 0.66f, 0.05f);
            break;
        case Icon::Clock:
            g.circle(0.0f, 0.0f, 0.78f);
            g.line(0.0f, -0.46f, 0.0f, 0.06f);
            g.line(0.0f, 0.06f, 0.34f, 0.28f);
            break;
        case Icon::Wifi:
            g.arc(0.0f, 0.48f, 0.82f, -2.25f, -0.89f, 16);
            g.arc(0.0f, 0.48f, 0.52f, -2.25f, -0.89f, 12);
            g.circleFilled(0.0f, 0.46f, 0.12f);
            break;
    }
}

Icon forCategory(int categoryIndex) {
    switch (categoryIndex) {
        case 0: return Icon::Eye;
        case 1: return Icon::Layout;
        case 2: return Icon::Bolt;
        case 3: return Icon::Sword;
        case 4: return Icon::Wrench;
        default: return Icon::Grid;
    }
}

} // namespace skynox::icons
