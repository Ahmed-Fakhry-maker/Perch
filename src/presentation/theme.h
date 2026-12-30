#pragma once
#include "../platform/windows_util.h"
#include <gdiplus.h>
#include <algorithm>
#include <cmath>
#include <dwmapi.h>
#include <uxtheme.h>

namespace dayapp { namespace ui {
// 0 follows Windows, 1 is light, 2 is dark, 3 is glass. Set once from the saved settings.
inline int& appearance() { static int choice = 0; return choice; }
// Glass is clear: the notch and the dock let the blurred screen through without coloring it, with dark
// theme's light text on top. Where Windows cannot blur, glass is the dark theme.
inline bool glassTheme() { return appearance() == 3; }
inline bool darkTheme() {
    if (appearance()) return appearance() != 1;
    DWORD light = 1, size = sizeof(light);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
    return light == 0;
}
// Windows' "Transparency effects" setting, on unless it was turned off.
inline bool transparencyEffects() {
    DWORD on = 1, size = sizeof(on);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"EnableTransparency", RRF_RT_REG_DWORD, nullptr, &on, &size);
    return on != 0;
}
// Asks Windows to blur what is behind a window, inside its region. The call is not in the SDK, so it is
// looked up; false where it is missing or refused.
// Text over clear glass uses plain gray smoothing: ClearType's red and blue edges are tuned for a solid background,
// and over glass they make letters look blurred next to the same text on a field or a button.
inline int textQuality(bool glass) { return glass ? ANTIALIASED_QUALITY : CLEARTYPE_QUALITY; }
inline bool blurBehind(HWND window, bool on) {
    struct Accent { int state, flags; DWORD color; int animation; };
    struct Data { int attribute; void* data; SIZE_T size; };
    using Set = BOOL(WINAPI*)(HWND, Data*);
    static const Set set = reinterpret_cast<Set>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetWindowCompositionAttribute")));
    if (!set) return false;
    Accent accent{on ? 3 : 0, 0, 0, 0}; // ACCENT_ENABLE_BLURBEHIND, or ACCENT_DISABLED
    Data data{19, &accent, sizeof(accent)}; // WCA_ACCENT_POLICY
    return set(window, &data) != FALSE;
}
// Every color in Perch: the notch, its tools, the cards and the dock all read this one table.
// The values are those of the "Perch compact" design. High contrast replaces them with system colors.
struct Palette {
    // Shared by the compact design.
    COLORREF canvas = RGB(0xF4,0xF7,0xF6), field = RGB(0xE6,0xEC,0xEA), raised = RGB(0xD9,0xE2,0xDF);
    COLORREF text = RGB(0x17,0x21,0x1F), muted = RGB(0x55,0x65,0x6A), divider = RGB(0xC6,0xD1,0xCE);
    COLORREF accent = RGB(0x15,0x6E,0x58), accentText = RGB(0xFF,0xFF,0xFF), selected = RGB(0xD3,0xED,0xE4);
    COLORREF important = RGB(0x8A,0x55,0x0B), danger = RGB(0xA3,0x32,0x32), dangerField = RGB(0xF7,0xE1,0xDF);
    // States and edges the design does not name.
    COLORREF accentHover = RGB(0x10,0x5C,0x49), accentPressed = RGB(0x0B,0x49,0x3A), importantField = RGB(0xF6,0xE8,0xD0);
    COLORREF edge = RGB(0xA9,0xB9,0xB6), disabledText = RGB(0x6E,0x7D,0x7F), disabledSurface = RGB(0xE9,0xEE,0xEC);
    // The cards at the lower right, the dock and the message sheets.
    COLORREF surface = RGB(0xFF,0xFF,0xFF), line = RGB(0xD6,0xDF,0xDD), hover = RGB(0xE6,0xEC,0xEA);
    COLORREF rail = RGB(0x10,0x17,0x19), railText = RGB(0xF4,0xF7,0xF6), railMuted = RGB(0xAA,0xB8,0xB8);
    // glass: the glass theme shows, because it was chosen, Windows' transparency effects are on and high contrast is off.
    // The canvas then moves one step to a color nothing else uses, and the notch lets exactly that color through.
    bool highContrast = false, dark = false, glass = false;
    void update() {
        *this = Palette{};
        HIGHCONTRASTW settings{}; settings.cbSize = sizeof(settings);
        highContrast = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(settings), &settings, 0)
            && (settings.dwFlags & HCF_HIGHCONTRASTON);
        if (highContrast) useSystem(); else if (darkTheme()) useDark();
        glass = !highContrast && glassTheme() && transparencyEffects();
        if (glass) useGlass();
    }
    // Glass: neutral panes over the shaded, blurred screen, with Perch's green kept for the logo, the bird and
    // whatever is chosen or primary. Panes are lighter than the glass, as raised things are on a dark surface, and
    // a light edge marks them. Every text color keeps at least 4.5:1 on its pane and on the glass over a white window.
    void useGlass() {
        useDark();
        canvas = RGB(0x1E,0x20,0x22);   // let through by the notch; it is also what soft edges of text and icons blend with
        field = RGB(0x33,0x37,0x3A); raised = RGB(0x41,0x46,0x4A); surface = field; hover = raised;
        muted = RGB(0xD5,0xDE,0xDE);    // brighter than dark's, since the glass may sit over a white window
        divider = RGB(0x4C,0x52,0x56); line = divider; edge = RGB(0x5E,0x65,0x69);
        selected = RGB(0x3F,0x5C,0x56); // a frosted green
        disabledText = RGB(0x8E,0x98,0x9A); disabledSurface = RGB(0x2A,0x2D,0x30);
        rail = canvas; railMuted = muted;
    }
    void useDark() {
        dark = true;
        canvas = RGB(0x10,0x17,0x19); field = RGB(0x1E,0x28,0x2B); raised = RGB(0x2B,0x37,0x3B);
        text = RGB(0xF4,0xF7,0xF6); muted = RGB(0xAA,0xB8,0xB8); divider = RGB(0x34,0x40,0x43);
        accent = RGB(0x80,0xE5,0xC5); accentText = RGB(0x10,0x17,0x19); selected = RGB(0x1C,0x36,0x31);
        important = RGB(0xFF,0xC6,0x6C); danger = RGB(0xFF,0x9B,0x92); dangerField = RGB(0x3A,0x24,0x23);
        accentHover = RGB(0x9C,0xED,0xD4); accentPressed = RGB(0x68,0xCD,0xAE); importantField = RGB(0x38,0x2D,0x1E);
        edge = RGB(0x70,0x85,0x86); disabledText = RGB(0x6E,0x7D,0x7F); disabledSurface = RGB(0x16,0x1E,0x20);
        surface = field; hover = raised; line = RGB(0x3A,0x46,0x4A);
    }
    void useSystem() {
        highContrast = true;
        canvas = field = raised = rail = surface = disabledSurface = dangerField = importantField = GetSysColor(COLOR_WINDOW);
        text = muted = line = divider = edge = danger = important = railText = railMuted = GetSysColor(COLOR_WINDOWTEXT);
        accent = accentHover = accentPressed = selected = hover = GetSysColor(COLOR_HIGHLIGHT);
        accentText = GetSysColor(COLOR_HIGHLIGHTTEXT); disabledText = GetSysColor(COLOR_GRAYTEXT);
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
// The edge of a pane on glass: a hairline of light, brighter along the top, as light catches the edge of glass.
inline void glassEdge(HDC dc, const RECT& rect, float radius, float thickness) {
    float inset = thickness / 2, x = rect.left + inset, y = rect.top + inset;
    float w = static_cast<float>(rect.right - rect.left) - thickness, h = static_cast<float>(rect.bottom - rect.top) - thickness;
    if (w <= 1 || h <= 1) return;
    Gdiplus::Graphics g(dc); g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias); g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    float d = std::min(std::max(0.f, radius - inset) * 2, std::min(w, h));
    Gdiplus::GraphicsPath path;
    path.AddArc(x, y, d, d, 180, 90); path.AddArc(x + w - d, y, d, d, 270, 90);
    path.AddArc(x + w - d, y + h - d, d, d, 0, 90); path.AddArc(x, y + h - d, d, d, 90, 90); path.CloseFigure();
    Gdiplus::LinearGradientBrush light(Gdiplus::PointF(0, y - 1), Gdiplus::PointF(0, y + h + 1), Gdiplus::Color(64, 255, 255, 255), Gdiplus::Color(14, 255, 255, 255));
    Gdiplus::Pen pen(&light, thickness); g.DrawPath(&pen, &path);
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
    Gdiplus::Graphics graphics(dc); graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias); graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    float half = thickness / 2, x = rect.left + half, y = rect.top + half, w = rect.right - rect.left - thickness, h = rect.bottom - rect.top - thickness;
    float d = std::min(radius * 2, std::min(w, h)); if (d <= 0) return;
    Gdiplus::GraphicsPath path; path.AddArc(x, y, d, d, 180.f, 90.f); path.AddArc(x+w-d, y, d, d, 270.f, 90.f);
    path.AddArc(x+w-d, y+h-d, d, d, 0.f, 90.f); path.AddArc(x, y+h-d, d, d, 90.f, 90.f); path.CloseFigure();
    Gdiplus::Pen pen(color(c), thickness); graphics.DrawPath(&pen, &path);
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
bool highContrast(); // the Windows setting, now
enum class Icon {
    // One icon for each feature and setting, so the same picture never means two things.
    Today, Task, Clock, Alarm, Break, Drop, Upcoming, Prayer, Adhan, NewTask, Add, Capture, Light, Dark, MatchWindows, Import, Alert,
    Completed, FollowScreen, Startup, NotchPrayer, NotchMedia, NotchHide, NotchAside, SearchTasks, Collapse, PageUp, PageDown,
    Check, List, Star, Search, Plus, Trash, Pencil, Chevron, Info, Stopwatch, Calendar, Power, Close, ChevronUp, ArrowOut, Undo, Pause, Settings, Sync, Focus, Theme, Save, Table, Folder, Exit, Keyboard, Window, Back, Pin, Note, Video, Play, Previous, Next, Shelf, Grid,
    // The tools added beside the core.
    Beads, PrayerLog, Ramadan, Hourglass, Water, Awake, Week, Gauge, NotchSystem, Battery, Speaker, MuteSound, SoundOutput, MuteMic,
    Brightness, Brighter, Dimmer, Wifi, Bluetooth, Airplane, Clipboard, KeepClipboard, Download, DownloadsFolder, Camera, Scan, ScanPicture,
    Cloud, NotchWeather, Sunny, ClearNight, Rain, Lyrics, NotchLyrics, Bird, NotchBird, Dock, ShowDock, HideTaskbar, Glass, NotchHover, BirdDock };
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
