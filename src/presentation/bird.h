#pragma once
#include "theme.h"

namespace dayapp {
// Perch's bird, drawn from its first logo, as a small companion on the closed notch. Each mood echoes
// something the notch already shows, so the bird is never the only sign of anything.
enum class BirdMood { Off, Perched, Asleep, Listening, Alert, Cheering };
// The bird sits on the closed notch, or on the dock. Dragged from one to the other, it asks for these features.
enum BirdMove { birdToDock = 1702, birdToNotch = 1703 };
// Where a dragged bird lands, by the height the pointer let go at: the dock in the lowest third of the screen,
// the notch in the highest, and nowhere new in between.
inline int birdLanding(long y, long top, long bottom) {
    long third = (bottom - top) / 3;
    return y >= bottom - third ? birdToDock : y < top + third ? birdToNotch : 0;
}

// Draws the bird facing right in a size x size box at (x, y), in pixels, on its perch.
inline void drawBird(Gdiplus::Graphics& g, float x, float y, float size, BirdMood mood, COLORREF body, COLORREF ink, COLORREF perch) {
    using namespace Gdiplus;
    if (mood == BirdMood::Off) return;
    GraphicsState saved = g.Save();
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    Pen rail(ui::color(perch), size * .06f); rail.SetStartCap(LineCapRound); rail.SetEndCap(LineCapRound);
    g.DrawLine(&rail, x + .14f * size, y + .92f * size, x + .86f * size, y + .92f * size);
    float lift = mood == BirdMood::Cheering ? -.07f : mood == BirdMood::Alert ? -.03f : mood == BirdMood::Asleep ? .03f : 0;
    g.TranslateTransform(x, y + lift * size);
    if (mood == BirdMood::Listening) { g.TranslateTransform(.5f * size, .5f * size); g.RotateTransform(-7); g.TranslateTransform(-.5f * size, -.5f * size); }
    auto at = [&](float px, float py) { return PointF(px * size, py * size); };
    PointF outline[] = {at(.04f,.60f), at(.22f,.55f),at(.31f,.14f),at(.62f,.14f), at(.74f,.14f),at(.82f,.21f),at(.84f,.31f),
        at(.88f,.34f),at(.92f,.36f),at(.97f,.39f), at(.92f,.42f),at(.88f,.44f),at(.84f,.45f),
        at(.83f,.66f),at(.67f,.80f),at(.47f,.80f), at(.29f,.80f),at(.14f,.73f),at(.04f,.60f)};
    GraphicsPath shape; shape.AddBeziers(outline, 19); shape.CloseFigure();
    SolidBrush fill(ui::color(body)), dark(ui::color(ink));
    g.FillPath(&fill, &shape);
    Pen line(ui::color(ink), std::max(1.f, size * .05f)); line.SetStartCap(LineCapRound); line.SetEndCap(LineCapRound);
    if (mood == BirdMood::Cheering) { // a wing raised over the back
        PointF wing[] = {at(.46f,.42f), at(.40f,.20f),at(.27f,.08f),at(.15f,.07f), at(.21f,.17f),at(.28f,.33f),at(.46f,.42f)};
        GraphicsPath feathers; feathers.AddBeziers(wing, 7); feathers.CloseFigure();
        SolidBrush light(ui::color(ui::blend(body, RGB(255, 255, 255), .35)));
        g.FillPath(&light, &feathers); g.DrawPath(&line, &feathers);
    }
    if (mood == BirdMood::Asleep) { // eye closed, and two small z's
        PointF lid[] = {at(.61f,.32f), at(.63f,.36f),at(.69f,.36f),at(.71f,.32f)};
        g.DrawBeziers(&line, lid, 4);
        Pen thin(ui::color(perch), std::max(1.f, size * .04f));
        auto z = [&](float zx, float zy, float w) { PointF p[] = {at(zx,zy), at(zx + w,zy), at(zx,zy + w), at(zx + w,zy + w)}; g.DrawLines(&thin, p, 4); };
        z(.80f, .02f, .11f); z(.93f, -.08f, .07f);
    } else {
        float r = size * (mood == BirdMood::Alert ? .085f : .06f);
        g.FillEllipse(&dark, .665f * size - r, .325f * size - r, 2 * r, 2 * r);
        if (mood == BirdMood::Alert) { // wide awake: a bright eye and a small round mouth
            SolidBrush shine(ui::color(body)); float s = r * .45f;
            g.FillEllipse(&shine, .665f * size - r * .2f, .325f * size - r * .75f, s, s);
            float m = size * .035f; g.DrawEllipse(&line, .60f * size - m, .52f * size - m, 2 * m, 2 * m);
        } else { // the first logo's smile
            PointF smile[] = {at(.50f,.50f), at(.55f,.59f),at(.66f,.59f),at(.72f,.49f)};
            g.DrawBeziers(&line, smile, 4);
        }
    }
    if (mood == BirdMood::Listening) { // a note over its back
        Pen stem(ui::color(perch), std::max(1.f, size * .05f));
        SolidBrush head(ui::color(perch));
        g.FillEllipse(&head, .13f * size, .10f * size, .10f * size, .08f * size);
        g.DrawLine(&stem, .225f * size, .14f * size, .225f * size, -.04f * size);
        g.DrawLine(&stem, .225f * size, -.04f * size, .31f * size, .01f * size);
    }
    g.Restore(saved);
}
inline void drawBird(HDC dc, float x, float y, float size, BirdMood mood, COLORREF body, COLORREF ink, COLORREF perch) {
    if (mood == BirdMood::Off) return;
    Gdiplus::Graphics g(dc);
    drawBird(g, x, y, size, mood, body, ink, perch);
}
}
