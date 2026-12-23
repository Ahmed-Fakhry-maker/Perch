#include "icon_paths.h"
#include "logo_path.h"
#include <vector>

namespace dayapp { namespace ui {
namespace {
// Windows system colors are never mixed, so high contrast leaves the tint out.
bool highContrast() {
    HIGHCONTRASTW settings{}; settings.cbSize = sizeof(settings);
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(settings), &settings, 0) && (settings.dwFlags & HCF_HIGHCONTRASTON);
}
}
void brandMark(HDC dc, float x, float y, float size, COLORREF foreground, COLORREF behind) {
    using namespace Gdiplus;
    Graphics graphics(dc); graphics.SetSmoothingMode(SmoothingModeAntiAlias); graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
    auto curve = [&](const float (*points)[2], int count) {
        std::vector<PointF> at; for (int i = 0; i < count; ++i) at.push_back(PointF(x + points[i][0] * size / 100, y + points[i][1] * size / 100));
        return at;
    };
    SolidBrush fill(color(foreground)), eye(color(behind));
    auto shape = [&](const float (*points)[2], int count) {
        auto at = curve(points, count); GraphicsPath path; path.AddBeziers(at.data(), count); path.CloseFigure(); graphics.FillPath(&fill, &path);
    };
    shape(logo::Bird, _countof(logo::Bird)); shape(logo::Notch, _countof(logo::Notch));
    bool tiny = size < 26; float r = (tiny ? 7.f : logo::Eye[2]) * size / 100;
    graphics.FillEllipse(&eye, x + logo::Eye[0] * size / 100 - r, y + logo::Eye[1] * size / 100 - r, 2 * r, 2 * r);
    if (tiny) return;
    Pen wing(color(behind), logo::WingWidth * size / 100); wing.SetStartCap(LineCapRound); wing.SetEndCap(LineCapRound);
    auto at = curve(logo::Wing, _countof(logo::Wing)); graphics.DrawBeziers(&wing, at.data(), _countof(logo::Wing));
}
void icon(HDC dc, Icon kind, float x, float y, float size, COLORREF foreground, bool solid) {
    using namespace Gdiplus;
    const short* next = paths::find(kind); if (!next) return;
    Graphics graphics(dc); graphics.SetSmoothingMode(SmoothingModeAntiAlias); graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
    Pen pen(color(foreground), std::max(1.4f, size / 12));
    pen.SetStartCap(LineCapRound); pen.SetEndCap(LineCapRound); pen.SetLineJoin(LineJoinRound);
    SolidBrush brush(color(foreground)), tint(Color(56, GetRValue(foreground), GetGValue(foreground), GetBValue(foreground)));
    auto point = [&] { PointF p(x + next[0] * size / 2400, y + next[1] * size / 2400); next += 2; return p; };
    while (*next != paths::End) {
        short paint = *next++;
        GraphicsPath path; PointF at;
        while (*next <= paths::M) switch (*next++) {
            case paths::M: path.StartFigure(); at = point(); break;
            case paths::L: { PointF to = point(); path.AddLine(at, to); at = to; break; }
            case paths::C: { PointF a = point(), b = point(), to = point(); path.AddBezier(at, a, b, to); at = to; break; }
            case paths::Z: path.CloseFigure(); break;
        }
        if (paint == paths::Tint) { if (!highContrast()) graphics.FillPath(&tint, &path); continue; }
        if (paint == paths::Solid || solid) graphics.FillPath(&brush, &path);
        if (paint == paths::Line) graphics.DrawPath(&pen, &path);
    }
}
} }
