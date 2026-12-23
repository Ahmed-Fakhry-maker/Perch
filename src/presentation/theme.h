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
enum class Icon { Check, List, Star, Search, Plus, Trash, Pencil, Chevron, Info, Stopwatch, Calendar, Power, Moon, Close, ChevronUp, ArrowOut, Undo, Pause, Settings, Sync, Focus, Theme, Save, Table, Folder, Exit, Bell, Keyboard, Window, Back, Pin, Note, Video, Play, Previous, Next, Shelf, Grid,
    Beads, Hourglass, Water, Cup, Gauge, Battery, Speaker, Mic, Sun, Wifi, Bluetooth, Airplane, Clipboard, Camera, Scan, Cloud, Dock, Share, Download, Bird };
// True when the first letter belongs to a right-to-left script, such as Arabic.
inline bool startsRightToLeft(const std::wstring& text) {
    for (wchar_t c : text) {
        if ((c >= 0x0590 && c <= 0x08FF && !(c >= 0x0660 && c <= 0x0669)) || (c >= 0xFB1D && c <= 0xFEFC)) return true;
        if ((c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z') || (c >= 0x00C0 && c < 0x0590)) return false;
    }
    return false;
}
// Drawn from resources/icons, on a square of this size. Solid fills an outline, as in a chosen star.
void icon(HDC dc, Icon kind, float x, float y, float size, COLORREF foreground, bool solid = false);

} }
