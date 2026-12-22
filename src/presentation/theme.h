#pragma once
#include "../platform/windows_util.h"
#include <gdiplus.h>
#include <algorithm>
#include <cmath>
#include <dwmapi.h>
#include <uxtheme.h>

namespace dayapp { namespace ui {
// 0 follows Windows, 1 is light, 2 is dark. Set once from the saved settings.
inline int& appearance() { static int choice = 0; return choice; }
inline bool darkTheme() {
    if (appearance()) return appearance() == 2;
    DWORD light = 1, size = sizeof(light);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
    return light == 0;
}
// All application surfaces share these semantic colors and drawing primitives.
struct Palette {
    COLORREF canvas = RGB(244,247,246), rail = RGB(16,23,25), surface = RGB(255,255,255);
    COLORREF text = RGB(23,33,31), muted = RGB(85,101,106), line = RGB(214,223,221);
    COLORREF accent = RGB(21,110,88), accentText = RGB(255,255,255), selected = RGB(216,239,231);
    COLORREF accentHover = RGB(16,92,73), accentPressed = RGB(11,73,58), disabledSurface = RGB(233,238,236);
    COLORREF danger = RGB(163,50,50), hover = RGB(230,236,234);
    COLORREF railText = RGB(244,247,246), railMuted = RGB(170,184,184), railSelected = RGB(38,49,52);
    COLORREF mint = RGB(128,229,197), success = RGB(16,23,25), important = RGB(149,96,20);
    bool highContrast = false, dark = false;
    void update() {
        *this = Palette{};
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
        } else if (darkTheme()) {
            dark = true;
            canvas = RGB(16,23,25); surface = RGB(30,39,42); text = RGB(236,241,240); muted = RGB(163,177,178); line = RGB(58,70,74);
            accent = RGB(128,229,197); accentText = RGB(16,23,25); selected = RGB(28,54,49);
            accentHover = RGB(156,237,212); accentPressed = RGB(104,205,174); disabledSurface = RGB(22,30,32);
            danger = RGB(255,155,146); hover = RGB(43,54,58); important = RGB(255,198,108);
        }
    }
};
inline Gdiplus::Color color(COLORREF c) { return Gdiplus::Color(255, GetRValue(c), GetGValue(c), GetBValue(c)); }
inline COLORREF blend(COLORREF from, COLORREF to, double amount) {
    auto mix = [&](int a, int b) { return static_cast<int>(a + (b - a) * amount + .5); };
    return RGB(mix(GetRValue(from), GetRValue(to)), mix(GetGValue(from), GetGValue(to)), mix(GetBValue(from), GetBValue(to)));
}
// Draws off screen and shows the result in one step, so nothing flickers.
class Buffered {
    HDC target_, dc_ = nullptr;
    RECT area_;
    HBITMAP bitmap_ = nullptr;
    HGDIOBJ old_ = nullptr;
public:
    Buffered(HDC target, const RECT& area) : target_(target), area_(area) {
        int w = std::max(1L, area.right - area.left), h = std::max(1L, area.bottom - area.top);
        dc_ = CreateCompatibleDC(target); bitmap_ = dc_ ? CreateCompatibleBitmap(target, w, h) : nullptr;
        if (!bitmap_) { if (dc_) DeleteDC(dc_); dc_ = nullptr; return; }
        old_ = SelectObject(dc_, bitmap_); SetViewportOrgEx(dc_, -area.left, -area.top, nullptr);
    }
    Buffered(const Buffered&) = delete;
    Buffered& operator=(const Buffered&) = delete;
    ~Buffered() {
        if (!dc_) return;
        SetViewportOrgEx(dc_, 0, 0, nullptr);
        BitBlt(target_, area_.left, area_.top, area_.right - area_.left, area_.bottom - area_.top, dc_, 0, 0, SRCCOPY);
        SelectObject(dc_, old_); DeleteObject(bitmap_); DeleteDC(dc_);
    }
    // Falls back to drawing directly when memory is short.
    HDC dc() const { return dc_ ? dc_ : target_; }
};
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
inline void outlined(HDC dc, const RECT& rect, float radius, COLORREF c, float thickness) {
    Gdiplus::Graphics graphics(dc); graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    float half = thickness / 2, x = rect.left + half, y = rect.top + half, w = rect.right - rect.left - thickness, h = rect.bottom - rect.top - thickness;
    float d = std::min(radius * 2, std::min(w, h)); if (d <= 0) return;
    Gdiplus::GraphicsPath path; path.AddArc(x, y, d, d, 180.f, 90.f); path.AddArc(x+w-d, y, d, d, 270.f, 90.f);
    path.AddArc(x+w-d, y+h-d, d, d, 0.f, 90.f); path.AddArc(x, y+h-d, d, d, 90.f, 90.f); path.CloseFigure();
    Gdiplus::Pen pen(color(c), thickness); graphics.DrawPath(&pen, &path);
}
// The Perch mark: a bird on a perch. tools/generate_icon.py draws the same shape for the app icon.
inline void brandMark(HDC dc, float x, float y, float size, COLORREF foreground, COLORREF behind) {
    using namespace Gdiplus;
    Graphics graphics(dc); graphics.SetSmoothingMode(SmoothingModeAntiAlias); graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
    bool tiny = size < 26;
    auto at = [&](float px, float py) { return PointF(x + px * size, y + py * size); };
    PointF body[] = {at(.04f,.60f), at(.22f,.55f),at(.31f,.14f),at(.62f,.14f), at(.74f,.14f),at(.82f,.21f),at(.84f,.31f),
        at(.88f,.34f),at(.92f,.36f),at(.97f,.39f), at(.92f,.42f),at(.88f,.44f),at(.84f,.45f),
        at(.83f,.66f),at(.67f,.80f),at(.47f,.80f), at(.29f,.80f),at(.14f,.73f),at(.04f,.60f)};
    GraphicsPath path; path.AddBeziers(body, 19); path.CloseFigure();
    SolidBrush fill(color(foreground)), eye(color(behind)); graphics.FillPath(&fill, &path);
    float r = size * (tiny ? .065f : .048f); graphics.FillEllipse(&eye, x + .665f * size - r, y + .325f * size - r, 2 * r, 2 * r);
    Pen perch(color(foreground), size * (tiny ? .105f : .09f)), wing(color(behind), size * .042f);
    for (Pen* pen : {&perch, &wing}) { pen->SetStartCap(LineCapRound); pen->SetEndCap(LineCapRound); }
    graphics.DrawLine(&perch, at(.14f,.905f), at(.86f,.905f));
    if (!tiny) graphics.DrawBezier(&wing, at(.30f,.55f), at(.40f,.68f), at(.56f,.64f), at(.60f,.50f));
}
inline void label(HDC dc, const std::wstring& text, RECT rect, HFONT font, COLORREF foreground, UINT flags = DT_LEFT) {
    auto old = SelectObject(dc, font); SetBkMode(dc, TRANSPARENT); SetTextColor(dc, foreground);
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &rect,
        flags | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(dc, old);
}
// Matches title bars, scroll bars and menus to the theme. Older Windows versions ignore what they lack.
inline void themeFrame(HWND window, const Palette& palette) {
    BOOL dark = palette.dark;
    if (FAILED(DwmSetWindowAttribute(window, 20, &dark, sizeof(dark)))) DwmSetWindowAttribute(window, 19, &dark, sizeof(dark));
    COLORREF caption = palette.highContrast ? 0xFFFFFFFF : palette.dark ? palette.rail : palette.canvas;
    DwmSetWindowAttribute(window, 35, &caption, sizeof(caption));
}
inline void themeScroll(HWND window, const Palette& palette) {
    SetWindowTheme(window, palette.dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
}
void themeMenus(const Palette& palette);
enum class Icon { Check, List, Star, Search, Plus, Trash, Pencil, Chevron, Info, Stopwatch, Calendar, Power, Moon, Close, ChevronUp, ArrowOut, Undo, Pause, Settings, Sync, Focus, Theme, Save, Table, Folder, Exit, Bell, Keyboard, Window, Back, Pin, Note, Video, Play, Previous, Next, Shelf,
    Beads, Hourglass, Drop, Cup, Gauge, Battery, Speaker, Mic, Sun, Wifi, Bluetooth, Airplane, Clipboard, Camera, Scan, Cloud, Dock, Share, Download, Bird };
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
    case Icon::Sync:
        graphics.DrawArc(&pen,x+size*.14f,y+size*.14f,size*.72f,size*.72f,200.f,130.f); graphics.DrawArc(&pen,x+size*.14f,y+size*.14f,size*.72f,size*.72f,20.f,130.f);
        line(.82f,.1f,.82f,.34f); line(.82f,.34f,.58f,.34f); line(.18f,.9f,.18f,.66f); line(.18f,.66f,.42f,.66f); break;
    case Icon::Pause: line(.32f,.2f,.32f,.8f); line(.68f,.2f,.68f,.8f); break;
    case Icon::Settings:
        for (int i = 0; i < 3; ++i) { float yy=.2f+i*.3f, knob=i==1?.66f:.34f; line(.1f,yy,.9f,yy);
            SolidBrush brush(color(foreground)); graphics.FillEllipse(&brush,x+size*(knob-.12f),y+size*(yy-.12f),size*.24f,size*.24f); } break;
    case Icon::Focus:
        graphics.DrawEllipse(&pen,x+size*.1f,y+size*.1f,size*.8f,size*.8f); line(.5f,.28f,.5f,.52f); line(.5f,.52f,.66f,.61f); break;
    case Icon::Theme: {
        graphics.DrawEllipse(&pen,x+size*.12f,y+size*.12f,size*.76f,size*.76f);
        SolidBrush brush(color(foreground)); graphics.FillPie(&brush,x+size*.12f,y+size*.12f,size*.76f,size*.76f,-90.f,180.f); break;
    }
    case Icon::Save: line(.5f,.12f,.5f,.6f); line(.28f,.4f,.5f,.62f); line(.5f,.62f,.72f,.4f); line(.14f,.64f,.14f,.86f); line(.14f,.86f,.86f,.86f); line(.86f,.86f,.86f,.64f); break;
    case Icon::Table: graphics.DrawRectangle(&pen,x+size*.12f,y+size*.17f,size*.76f,size*.66f); line(.12f,.39f,.88f,.39f); line(.12f,.61f,.88f,.61f); line(.4f,.17f,.4f,.83f); break;
    case Icon::Folder: line(.1f,.22f,.38f,.22f); line(.38f,.22f,.48f,.34f); line(.48f,.34f,.9f,.34f); line(.9f,.34f,.9f,.82f); line(.9f,.82f,.1f,.82f); line(.1f,.82f,.1f,.22f); break;
    case Icon::Exit: line(.56f,.14f,.16f,.14f); line(.16f,.14f,.16f,.86f); line(.16f,.86f,.56f,.86f); line(.4f,.5f,.88f,.5f); line(.7f,.32f,.88f,.5f); line(.88f,.5f,.7f,.68f); break;
    case Icon::Bell:
        graphics.DrawArc(&pen,x+size*.24f,y+size*.12f,size*.52f,size*.6f,180.f,180.f); line(.24f,.42f,.24f,.6f); line(.76f,.42f,.76f,.6f);
        line(.24f,.6f,.14f,.74f); line(.76f,.6f,.86f,.74f); line(.14f,.74f,.86f,.74f); line(.43f,.88f,.57f,.88f); break;
    case Icon::Keyboard: graphics.DrawRectangle(&pen,x+size*.08f,y+size*.24f,size*.84f,size*.52f); line(.24f,.42f,.25f,.42f); line(.42f,.42f,.43f,.42f); line(.59f,.42f,.6f,.42f); line(.76f,.42f,.77f,.42f); line(.32f,.6f,.68f,.6f); break;
    case Icon::Window: graphics.DrawRectangle(&pen,x+size*.1f,y+size*.16f,size*.8f,size*.68f); line(.1f,.36f,.9f,.36f); break;
    case Icon::Back: line(.62f,.2f,.34f,.5f); line(.34f,.5f,.62f,.8f); break;
    case Icon::Pin: line(.34f,.1f,.66f,.1f); line(.4f,.1f,.37f,.46f); line(.6f,.1f,.63f,.46f); line(.37f,.46f,.24f,.58f); line(.63f,.46f,.76f,.58f); line(.24f,.58f,.76f,.58f); line(.5f,.58f,.5f,.92f); break;
    case Icon::Note: {
        line(.38f,.76f,.38f,.2f); line(.38f,.2f,.84f,.12f); line(.84f,.12f,.84f,.66f);
        SolidBrush brush(color(foreground)); graphics.FillEllipse(&brush,x+size*.12f,y+size*.65f,size*.28f,size*.23f); graphics.FillEllipse(&brush,x+size*.58f,y+size*.55f,size*.28f,size*.23f); break;
    }
    case Icon::Video: {
        graphics.DrawRectangle(&pen,x+size*.07f,y+size*.17f,size*.86f,size*.66f);
        PointF play[] = {PointF(x+size*.4f,y+size*.34f), PointF(x+size*.4f,y+size*.66f), PointF(x+size*.67f,y+size*.5f)};
        SolidBrush brush(color(foreground)); graphics.FillPolygon(&brush,play,3); break;
    }
    case Icon::Play: {
        PointF play[] = {PointF(x+size*.28f,y+size*.16f), PointF(x+size*.28f,y+size*.84f), PointF(x+size*.84f,y+size*.5f)};
        SolidBrush brush(color(foreground)); graphics.FillPolygon(&brush,play,3); break;
    }
    case Icon::Previous: case Icon::Next: {
        bool back = kind == Icon::Previous;
        auto at = [&](float u) { return back ? 1 - u : u; };
        PointF play[] = {PointF(x+size*at(.18f),y+size*.2f), PointF(x+size*at(.18f),y+size*.8f), PointF(x+size*at(.66f),y+size*.5f)};
        SolidBrush brush(color(foreground)); graphics.FillPolygon(&brush,play,3);
        line(at(.8f),.2f,at(.8f),.8f); break;
    }
    case Icon::Shelf:
        line(.1f,.5f,.3f,.5f); line(.3f,.5f,.38f,.64f); line(.38f,.64f,.62f,.64f); line(.62f,.64f,.7f,.5f); line(.7f,.5f,.9f,.5f);
        line(.1f,.5f,.1f,.84f); line(.1f,.84f,.9f,.84f); line(.9f,.84f,.9f,.5f);
        line(.5f,.12f,.5f,.42f); line(.38f,.3f,.5f,.42f); line(.5f,.42f,.62f,.3f); break;
    case Icon::Chevron: line(.25f,.38f,.5f,.63f); line(.5f,.63f,.75f,.38f); break;
    case Icon::Beads: {
        float r = size * .075f;
        for (int i = 0; i < 10; ++i) {
            if (i == 5) continue; // the tassel hangs from the gap
            float a = -1.5708f + i * .6283f, cx = x + size * (.5f + .3f * std::cos(a)), cy = y + size * (.42f + .3f * std::sin(a));
            graphics.DrawEllipse(&pen, cx - r, cy - r, 2 * r, 2 * r);
        }
        line(.5f,.72f,.5f,.86f); line(.5f,.86f,.42f,.94f); line(.5f,.86f,.58f,.94f); break;
    }
    case Icon::Hourglass:
        line(.24f,.1f,.76f,.1f); line(.24f,.9f,.76f,.9f);
        line(.3f,.1f,.5f,.5f); line(.5f,.5f,.3f,.9f); line(.7f,.1f,.5f,.5f); line(.5f,.5f,.7f,.9f); line(.38f,.82f,.62f,.82f); break;
    case Icon::Drop:
        graphics.DrawArc(&pen,x+size*.22f,y+size*.4f,size*.56f,size*.5f,-20.f,220.f);
        line(.5f,.08f,.763f,.564f); line(.5f,.08f,.237f,.564f); break;
    case Icon::Cup:
        line(.16f,.4f,.7f,.4f); line(.16f,.4f,.22f,.84f); line(.22f,.84f,.64f,.84f); line(.64f,.84f,.7f,.4f);
        graphics.DrawArc(&pen,x+size*.6f,y+size*.46f,size*.24f,size*.22f,-90.f,180.f);
        line(.34f,.1f,.34f,.26f); line(.52f,.1f,.52f,.26f); break;
    case Icon::Gauge:
        graphics.DrawArc(&pen,x+size*.08f,y+size*.2f,size*.84f,size*.84f,180.f,180.f);
        line(.5f,.62f,.72f,.38f); line(.08f,.62f,.2f,.62f); line(.8f,.62f,.92f,.62f); break;
    case Icon::Battery: {
        graphics.DrawRectangle(&pen,x+size*.06f,y+size*.3f,size*.78f,size*.4f); line(.92f,.43f,.92f,.57f);
        if (solid) { SolidBrush brush(color(foreground)); graphics.FillRectangle(&brush,x+size*.13f,y+size*.37f,size*.48f,size*.26f); }
        break;
    }
    case Icon::Speaker:
        line(.1f,.38f,.28f,.38f); line(.28f,.38f,.5f,.18f); line(.5f,.18f,.5f,.82f); line(.5f,.82f,.28f,.62f); line(.28f,.62f,.1f,.62f); line(.1f,.62f,.1f,.38f);
        graphics.DrawArc(&pen,x+size*.44f,y+size*.32f,size*.24f,size*.36f,-55.f,110.f);
        if (!solid) graphics.DrawArc(&pen,x+size*.44f,y+size*.16f,size*.44f,size*.68f,-55.f,110.f); // solid: muted, a single wave
        break;
    case Icon::Mic:
        graphics.DrawArc(&pen,x+size*.36f,y+size*.08f,size*.28f,size*.28f,180.f,180.f);
        graphics.DrawArc(&pen,x+size*.36f,y+size*.34f,size*.28f,size*.28f,0.f,180.f);
        line(.36f,.22f,.36f,.48f); line(.64f,.22f,.64f,.48f);
        graphics.DrawArc(&pen,x+size*.22f,y+size*.3f,size*.56f,size*.44f,0.f,180.f);
        line(.5f,.74f,.5f,.9f); line(.36f,.9f,.64f,.9f);
        if (solid) line(.14f,.1f,.86f,.9f); // muted
        break;
    case Icon::Sun:
        graphics.DrawEllipse(&pen,x+size*.32f,y+size*.32f,size*.36f,size*.36f);
        for (int i = 0; i < 8; ++i) {
            float a = i * .7854f, c = std::cos(a), n = std::sin(a);
            line(.5f+.3f*c,.5f+.3f*n,.5f+.42f*c,.5f+.42f*n);
        }
        break;
    case Icon::Wifi: {
        for (float r : {.6f, .4f, .2f}) graphics.DrawArc(&pen,x+size*(.5f-r),y+size*(.86f-r),size*2*r,size*2*r,230.f,80.f);
        SolidBrush brush(color(foreground)); graphics.FillEllipse(&brush,x+size*.44f,y+size*.8f,size*.12f,size*.12f);
        if (solid) line(.14f,.12f,.86f,.92f); // off
        break;
    }
    case Icon::Bluetooth:
        line(.28f,.3f,.7f,.68f); line(.7f,.68f,.5f,.88f); line(.5f,.88f,.5f,.12f); line(.5f,.12f,.7f,.32f); line(.7f,.32f,.28f,.7f);
        if (solid) line(.14f,.12f,.86f,.92f);
        break;
    case Icon::Airplane:
        line(.5f,.1f,.5f,.8f); line(.12f,.56f,.5f,.38f); line(.5f,.38f,.88f,.56f); line(.32f,.9f,.5f,.8f); line(.5f,.8f,.68f,.9f); break;
    case Icon::Clipboard:
        graphics.DrawRectangle(&pen,x+size*.18f,y+size*.16f,size*.64f,size*.76f);
        graphics.DrawRectangle(&pen,x+size*.36f,y+size*.08f,size*.28f,size*.14f);
        line(.3f,.46f,.7f,.46f); line(.3f,.62f,.7f,.62f); line(.3f,.78f,.56f,.78f); break;
    case Icon::Camera:
        graphics.DrawRectangle(&pen,x+size*.08f,y+size*.3f,size*.84f,size*.54f);
        line(.32f,.3f,.4f,.18f); line(.4f,.18f,.6f,.18f); line(.6f,.18f,.68f,.3f);
        graphics.DrawEllipse(&pen,x+size*.34f,y+size*.41f,size*.32f,size*.32f); break;
    case Icon::Scan:
        line(.1f,.3f,.1f,.1f); line(.1f,.1f,.3f,.1f); line(.7f,.1f,.9f,.1f); line(.9f,.1f,.9f,.3f);
        line(.9f,.7f,.9f,.9f); line(.9f,.9f,.7f,.9f); line(.3f,.9f,.1f,.9f); line(.1f,.9f,.1f,.7f);
        line(.34f,.34f,.66f,.34f); line(.5f,.34f,.5f,.68f); break;
    case Icon::Cloud:
        graphics.DrawArc(&pen,x+size*.1f,y+size*.44f,size*.32f,size*.32f,90.f,180.f);
        graphics.DrawArc(&pen,x+size*.26f,y+size*.24f,size*.48f,size*.48f,180.f,180.f);
        graphics.DrawArc(&pen,x+size*.6f,y+size*.44f,size*.32f,size*.32f,270.f,180.f);
        line(.26f,.76f,.76f,.76f); break;
    case Icon::Dock:
        graphics.DrawRectangle(&pen,x+size*.06f,y+size*.58f,size*.88f,size*.3f);
        for (float left : {.17f, .43f, .69f}) graphics.DrawRectangle(&pen,x+size*left,y+size*.65f,size*.14f,size*.16f);
        line(.3f,.16f,.7f,.16f); line(.3f,.16f,.3f,.44f); line(.7f,.16f,.7f,.44f); line(.3f,.44f,.7f,.44f); break;
    case Icon::Share: {
        float r = size * .1f;
        for (auto p : {PointF(.74f,.2f), PointF(.26f,.5f), PointF(.74f,.8f)}) graphics.DrawEllipse(&pen,x+size*p.X-r,y+size*p.Y-r,2*r,2*r);
        line(.35f,.45f,.65f,.26f); line(.35f,.55f,.65f,.74f); break;
    }
    case Icon::Download: line(.5f,.12f,.5f,.62f); line(.3f,.44f,.5f,.64f); line(.5f,.64f,.7f,.44f); line(.16f,.86f,.84f,.86f); break;
    case Icon::Bird: {
        auto at = [&](float px, float py) { return PointF(x + px * size, y + py * size); };
        PointF body[] = {at(.04f,.60f), at(.22f,.55f),at(.31f,.14f),at(.62f,.14f), at(.74f,.14f),at(.82f,.21f),at(.84f,.31f),
            at(.88f,.34f),at(.92f,.36f),at(.97f,.39f), at(.92f,.42f),at(.88f,.44f),at(.84f,.45f),
            at(.83f,.66f),at(.67f,.80f),at(.47f,.80f), at(.29f,.80f),at(.14f,.73f),at(.04f,.60f)};
        GraphicsPath path; path.AddBeziers(body, 19); path.CloseFigure(); graphics.DrawPath(&pen, &path);
        SolidBrush brush(color(foreground)); float r = size * .06f; graphics.FillEllipse(&brush, x + .665f * size - r, y + .325f * size - r, 2 * r, 2 * r);
        line(.14f,.92f,.86f,.92f); break;
    }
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
