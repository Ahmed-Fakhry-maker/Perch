#include "logo.h"
#include "logo_path.h"
#include "motion.h"
#include "theme.h"
#include <cmath>

namespace dayapp { namespace ui {
namespace {
using namespace Gdiplus;
double started = -LogoFlight;
// Rises from 0 to 1 and returns, starting and ending softly.
float swell(double time, double from, double length) {
    double t = (time - from) / length; if (t <= 0 || t >= 1) return 0;
    double s = std::sin(t * 3.14159265358979); return static_cast<float>(s * s);
}
struct Pose {
    float beat, lift, blink, light; // light: 0 to 1 along the perch, or -1
    explicit Pose(double time) {
        beat = swell(time, 0, 450) + swell(time, 450, 450); lift = 4 * swell(time, 0, 900);
        blink = swell(time, 1180, 150);
        light = time > 750 && time < LogoFlight ? static_cast<float>((time - 750) / (LogoFlight - 750)) : -1;
    }
};
template<int count> void trace(GraphicsPath& path, const float (&points)[count][2]) {
    PointF at[count]; for (int i = 0; i < count; ++i) at[i] = PointF(points[i][0], points[i][1]);
    path.AddBeziers(at, count); path.CloseFigure();
}
template<int count> void fillShape(Graphics& graphics, const float (&points)[count][2], const logo::Paint& paint) {
    GraphicsPath path; trace(path, points);
    // GDI+ repeats a gradient past its ends, so this one runs on in the end colors.
    float dx = 2 * (paint.x2 - paint.x1), dy = 2 * (paint.y2 - paint.y1);
    LinearGradientBrush brush(PointF(paint.x1 - dx, paint.y1 - dy), PointF(paint.x2 + dx, paint.y2 + dy), color(paint.first), color(paint.last));
    Color colors[] = {color(paint.first), color(paint.first), color(paint.last), color(paint.last)};
    float stops[] = {0, .4f, .6f, 1}; brush.SetInterpolationColors(colors, stops, 4);
    graphics.FillPath(&brush, &path);
}
void smooth(Graphics& graphics) { graphics.SetSmoothingMode(SmoothingModeAntiAlias); graphics.SetPixelOffsetMode(PixelOffsetModeHalf); }
// Draws on the 100-unit square of the drawing. A plain mark has one color.
void drawMark(Graphics& graphics, bool plain, COLORREF foreground, COLORREF behind, bool tiny, double time) {
    Pose pose(time); SolidBrush fill(color(foreground)), back(color(behind));
    GraphicsPath perch; trace(perch, logo::Perch);
    if (plain) graphics.FillPath(&fill, &perch);
    else {
        fillShape(graphics, logo::Perch, logo::PerchPaint);
        if (pose.light >= 0) { // a soft light runs toward what's next
            float at = 12 + 76 * pose.light, half = 12; int strength = static_cast<int>(230 * std::sin(pose.light * 3.14159265f));
            LinearGradientBrush light(PointF(at - half, 79), PointF(at + half, 79), Color(0, 255, 255, 255), Color(0, 255, 255, 255));
            Color colors[] = {Color(0, 255, 255, 255), Color(static_cast<BYTE>(strength), 255, 255, 255), Color(0, 255, 255, 255)};
            float stops[] = {0, .5f, 1}; light.SetInterpolationColors(colors, stops, 3);
            auto state = graphics.Save(); graphics.IntersectClip(RectF(at - half + .1f, 70, 2 * half - .2f, 18));
            graphics.FillPath(&light, &perch); graphics.Restore(state);
        }
    }
    graphics.TranslateTransform(0, -pose.lift);
    auto wing = [&](float turn, float shrink, auto draw) {
        auto state = graphics.Save(); float scale = 1 - shrink * pose.beat;
        graphics.TranslateTransform(56, 54); graphics.RotateTransform(-turn * pose.beat); graphics.ScaleTransform(scale, scale); graphics.TranslateTransform(-56, -54);
        draw(); graphics.Restore(state);
    };
    wing(20, .3f, [&] {
        if (!plain) { fillShape(graphics, logo::Farwing, logo::FarwingPaint); return; }
        GraphicsPath path; trace(path, logo::Farwing); graphics.FillPath(&fill, &path);
    });
    if (plain) { GraphicsPath path; trace(path, logo::Body); graphics.FillPath(&fill, &path); }
    else fillShape(graphics, logo::Body, logo::BodyPaint);
    wing(34, .35f, [&] {
        if (!plain) { fillShape(graphics, logo::Wing, logo::WingPaint); return; }
        GraphicsPath path; trace(path, logo::Wing); Pen edge(color(behind), tiny ? 9.f : 6.f); edge.SetLineJoin(LineJoinRound);
        graphics.DrawPath(&edge, &path); graphics.FillPath(&fill, &path);
    });
    float r = tiny ? logo::SmallEye : logo::Eye[2], h = r * (1 - .9f * pose.blink); SolidBrush eye(color(logo::EyeColor));
    graphics.FillEllipse(plain ? &back : &eye, logo::Eye[0] - r, logo::Eye[1] - h, 2 * r, 2 * h);
}
}
void flyLogo() { if (motionEnabled()) started = preciseNow(); }
double logoTime() { return std::min(LogoFlight, preciseNow() - started); }
void brandMark(HDC dc, float x, float y, float size, COLORREF foreground, COLORREF behind, double time) {
    Graphics graphics(dc); smooth(graphics);
    graphics.TranslateTransform(x + size / 2, y + size / 2); graphics.ScaleTransform(size / logo::Mark[2], size / logo::Mark[2]);
    graphics.TranslateTransform(-logo::Mark[0], -logo::Mark[1]);
    bool dark = GetRValue(behind) * 3 + GetGValue(behind) * 6 + GetBValue(behind) < 10 * 80;
    drawMark(graphics, highContrast() || !dark, foreground, behind, size < 26, time);
}
HICON brandIcon(int size, double time) {
    Bitmap bitmap(size, size, PixelFormat32bppARGB);
    {
        Graphics graphics(&bitmap); smooth(graphics); graphics.ScaleTransform(size / 100.f, size / 100.f);
        fillShape(graphics, logo::Tile, logo::TilePaint);
        bool tiny = size <= logo::Small;
        if (tiny) {
            graphics.TranslateTransform(logo::Mark[0], logo::Mark[1]); graphics.ScaleTransform(logo::SmallZoom, logo::SmallZoom);
            graphics.TranslateTransform(-logo::Mark[0], -logo::Mark[1]);
        }
        drawMark(graphics, false, 0, 0, tiny, time);
    }
    HICON icon = nullptr;
    return bitmap.GetHICON(&icon) == Ok ? icon : nullptr;
}
} }
