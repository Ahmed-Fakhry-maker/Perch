#pragma once
#include "../platform/windows_util.h"
#include <gdiplus.h>
#include <algorithm>
#include <cmath>

namespace dayapp { namespace ui {
// All application surfaces share these semantic colors and drawing primitives.
struct Palette {
    COLORREF canvas = RGB(244,247,246), rail = RGB(16,23,25), surface = RGB(255,255,255);
    COLORREF text = RGB(23,33,31), muted = RGB(85,101,106), line = RGB(214,223,221);
    COLORREF accent = RGB(21,110,88), accentText = RGB(255,255,255), selected = RGB(216,239,231);
    COLORREF accentHover = RGB(16,92,73), accentPressed = RGB(11,73,58), disabledSurface = RGB(233,238,236);
    COLORREF danger = RGB(163,50,50), hover = RGB(230,236,234);
    COLORREF railText = RGB(244,247,246), railMuted = RGB(170,184,184), railSelected = RGB(38,49,52);
    COLORREF mint = RGB(128,229,197), success = RGB(16,23,25), important = RGB(149,96,20);
    bool highContrast = false;
    void update() {
        HIGHCONTRASTW settings{}; settings.cbSize = sizeof(settings);
        highContrast = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(settings), &settings, 0)
            && (settings.dwFlags & HCF_HIGHCONTRASTON);
        if (highContrast) {
            canvas = rail = surface = GetSysColor(COLOR_WINDOW);
            text = muted = GetSysColor(COLOR_WINDOWTEXT); line = GetSysColor(COLOR_WINDOWTEXT);
            accent = selected = hover = GetSysColor(COLOR_HIGHLIGHT); accentText = GetSysColor(COLOR_HIGHLIGHTTEXT);
            accentHover = accentPressed = GetSysColor(COLOR_HIGHLIGHT);
            disabledSurface = GetSysColor(COLOR_WINDOW);
            danger = GetSysColor(COLOR_WINDOWTEXT);
            railText = railMuted = GetSysColor(COLOR_WINDOWTEXT);
            railSelected = GetSysColor(COLOR_HIGHLIGHT);
            mint = GetSysColor(COLOR_HIGHLIGHTTEXT);
            success = important = GetSysColor(COLOR_WINDOWTEXT);
        }
    }
};
inline Gdiplus::Color color(COLORREF c) { return Gdiplus::Color(255, GetRValue(c), GetGValue(c), GetBValue(c)); }
inline void fill(HDC dc, RECT rect, COLORREF c) {
    HBRUSH brush = CreateSolidBrush(c); FillRect(dc, &rect, brush); DeleteObject(brush);
}
inline void rounded(HDC dc, const RECT& rect, float radius, COLORREF background, COLORREF border, bool outline = true) {
    if (rect.right <= rect.left || rect.bottom <= rect.top) return;
    Gdiplus::Graphics graphics(dc); graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    float x = static_cast<float>(rect.left) + .5f, y = static_cast<float>(rect.top) + .5f;
    float width = static_cast<float>(rect.right - rect.left) - 1, height = static_cast<float>(rect.bottom - rect.top) - 1;
    float diameter = std::min(radius * 2, std::min(width, height));
    Gdiplus::GraphicsPath path;
    path.AddArc(x, y, diameter, diameter, 180, 90);
    path.AddArc(x + width - diameter, y, diameter, diameter, 270, 90);
    path.AddArc(x + width - diameter, y + height - diameter, diameter, diameter, 0, 90);
    path.AddArc(x, y + height - diameter, diameter, diameter, 90, 90); path.CloseFigure();
    Gdiplus::SolidBrush brush(color(background)); graphics.FillPath(&brush, &path);
    if (outline) { Gdiplus::Pen pen(color(border), 1); graphics.DrawPath(&pen, &path); }
}
inline void label(HDC dc, const std::wstring& text, RECT rect, HFONT font, COLORREF foreground, UINT flags = DT_LEFT) {
    auto old = SelectObject(dc, font); SetBkMode(dc, TRANSPARENT); SetTextColor(dc, foreground);
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &rect,
        flags | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(dc, old);
}
enum class Icon { Check, List, Star, Search, Plus, Trash, Pencil, Chevron, Info, Stopwatch, Calendar, Power, Moon, Close, ChevronUp, ArrowOut, Undo, Pause, Settings };
// True when the first letter belongs to a right-to-left script, such as Arabic.
inline bool startsRightToLeft(const std::wstring& text) {
    for (wchar_t c : text) {
        if ((c >= 0x0590 && c <= 0x08FF && !(c >= 0x0660 && c <= 0x0669)) || (c >= 0xFB1D && c <= 0xFEFC)) return true;
        if ((c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z') || (c >= 0x00C0 && c < 0x0590)) return false;
    }
    return false;
}
inline void icon(HDC dc, Icon kind, float x, float y, float size, COLORREF foreground, bool solid = false) {
    using namespace Gdiplus;
    Graphics graphics(dc); graphics.SetSmoothingMode(SmoothingModeAntiAlias);
    Pen pen(color(foreground), std::max(1.4f, size / 12));
    pen.SetStartCap(LineCapRound); pen.SetEndCap(LineCapRound); pen.SetLineJoin(LineJoinRound);
    auto line = [&](float x1, float y1, float x2, float y2) { graphics.DrawLine(&pen, x+x1*size, y+y1*size, x+x2*size, y+y2*size); };
    switch (kind) {
    case Icon::Moon:
        graphics.DrawBezier(&pen,x+size*.60f,y+size*.10f,x-size*.02f,y+size*.01f,
            x-size*.05f,y+size*.89f,x+size*.51f,y+size*.90f);
        graphics.DrawBezier(&pen,x+size*.51f,y+size*.90f,x+size*.70f,y+size*.90f,
            x+size*.84f,y+size*.77f,x+size*.90f,y+size*.62f);
        graphics.DrawBezier(&pen,x+size*.90f,y+size*.62f,x+size*.54f,y+size*.70f,
            x+size*.37f,y+size*.33f,x+size*.60f,y+size*.10f);break;
    case Icon::Power:
        graphics.DrawArc(&pen,x+size*.15f,y+size*.15f,size*.7f,size*.7f,-55.f,290.f);
        line(.5f,.06f,.5f,.48f);break;
    case Icon::Calendar:
        graphics.DrawRectangle(&pen,x+size*.13f,y+size*.21f,size*.74f,size*.66f);
        line(.13f,.4f,.87f,.4f);line(.32f,.1f,.32f,.31f);line(.68f,.1f,.68f,.31f);
        line(.3f,.56f,.42f,.56f);line(.58f,.56f,.7f,.56f);line(.3f,.72f,.42f,.72f);break;
    case Icon::Stopwatch:
        graphics.DrawEllipse(&pen,x+size*.17f,y+size*.23f,size*.66f,size*.66f);
        line(.5f,.23f,.5f,.1f); line(.37f,.1f,.63f,.1f);
        line(.5f,.56f,.5f,.36f); line(.5f,.56f,.65f,.65f); break;
    case Icon::Close: line(.22f,.22f,.78f,.78f); line(.78f,.22f,.22f,.78f); break;
    case Icon::ChevronUp: line(.18f,.65f,.5f,.35f); line(.5f,.35f,.82f,.65f); break;
    case Icon::ArrowOut: line(.2f,.8f,.82f,.18f); line(.34f,.18f,.82f,.18f); line(.82f,.18f,.82f,.66f); break;
    case Icon::Undo:
        line(.08f,.4f,.34f,.14f); line(.08f,.4f,.34f,.66f); line(.08f,.4f,.6f,.4f);
        graphics.DrawArc(&pen,x+size*.3f,y+size*.4f,size*.6f,size*.46f,-90.f,120.f); break;
    case Icon::Pause: line(.32f,.2f,.32f,.8f); line(.68f,.2f,.68f,.8f); break;
    case Icon::Settings:
        for (int i = 0; i < 3; ++i) { float yy=.2f+i*.3f, knob=i==1?.66f:.34f; line(.1f,yy,.9f,yy);
            SolidBrush brush(color(foreground)); graphics.FillEllipse(&brush,x+size*(knob-.12f),y+size*(yy-.12f),size*.24f,size*.24f); } break;
    case Icon::Chevron: line(.25f,.38f,.5f,.63f); line(.5f,.63f,.75f,.38f); break;
    case Icon::Info: graphics.DrawEllipse(&pen,x+size*.1f,y+size*.1f,size*.8f,size*.8f); line(.5f,.45f,.5f,.72f); line(.5f,.28f,.5f,.29f); break;
    case Icon::Check: line(.18f,.51f,.42f,.74f); line(.42f,.74f,.84f,.24f); break;
    case Icon::Plus: line(.5f,.18f,.5f,.82f); line(.18f,.5f,.82f,.5f); break;
    case Icon::List:
        for (int i = 0; i < 3; ++i) { float yy=.24f+i*.26f; line(.34f,yy,.86f,yy); line(.12f,yy,.16f,yy); } break;
    case Icon::Star: {
        PointF points[10];
        for (int i=0; i<10; ++i) { double angle = -1.57079632679 + i * .6283185307; float r = i%2 ? .21f : .45f;
            points[i] = PointF(x+size*(.5f+r*static_cast<float>(std::cos(angle))), y+size*(.5f+r*static_cast<float>(std::sin(angle)))); }
        if (solid) { SolidBrush brush(color(foreground)); graphics.FillPolygon(&brush, points, 10); }
        else graphics.DrawPolygon(&pen, points, 10);
        break;
    }
    case Icon::Search: graphics.DrawEllipse(&pen,x+size*.12f,y+size*.1f,size*.56f,size*.56f); line(.61f,.61f,.87f,.87f); break;
    case Icon::Trash: line(.2f,.28f,.8f,.28f); line(.35f,.12f,.65f,.12f); line(.28f,.3f,.34f,.86f); line(.72f,.3f,.66f,.86f); line(.34f,.86f,.66f,.86f); break;
    case Icon::Pencil: line(.2f,.7f,.68f,.18f); line(.68f,.18f,.82f,.32f); line(.82f,.32f,.34f,.82f); line(.34f,.82f,.17f,.85f); line(.17f,.85f,.2f,.7f); break;
    }
}

} }
