#include "icon_paths.h"

namespace dayapp { namespace ui {
namespace {
// Windows system colors are never mixed, so high contrast leaves the tint out.
bool highContrast() {
    HIGHCONTRASTW settings{}; settings.cbSize = sizeof(settings);
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(settings), &settings, 0) && (settings.dwFlags & HCF_HIGHCONTRASTON);
}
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
