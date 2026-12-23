#pragma once
#include "../platform/windows_util.h"
#include <commctrl.h>
#include <algorithm>
#include <climits>
#include <functional>
#include "theme.h"

namespace dayapp { namespace ui {

inline int windowDpi(HWND window) {
    using GetDpi = UINT (WINAPI*)(HWND);
    static auto getDpi = reinterpret_cast<GetDpi>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
    if (getDpi && window) return static_cast<int>(getDpi(window));
    HDC dc = GetDC(window); int dpi = GetDeviceCaps(dc, LOGPIXELSX); ReleaseDC(window, dc); return dpi;
}

inline RECT monitorWorkArea(HWND window) {
    MONITORINFO info{}; info.cbSize = sizeof(info);
    GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &info);
    return info.rcWork;
}

inline int wrappedTextHeight(HWND control, int dpi, int width, int minimum = 0) {
    HDC dc = GetDC(control);
    auto old = SelectObject(dc, reinterpret_cast<HFONT>(SendMessageW(control, WM_GETFONT, 0, 0)));
    RECT bounds{0, 0, MulDiv(std::max(1, width), dpi, 96), 0};
    auto text = windowText(control);
    DrawTextW(dc, text.c_str(), -1, &bounds, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, old); ReleaseDC(control, dc);
    return std::max(minimum, MulDiv(bounds.bottom, 96, dpi) + 4);
}

inline void minimumClientSize(HWND window, LPARAM value, int dpi, int width, int height) {
    RECT bounds{0, 0, MulDiv(width, dpi, 96), MulDiv(height, dpi, 96)};
    AdjustWindowRectEx(&bounds, static_cast<DWORD>(GetWindowLongPtrW(window, GWL_STYLE)), FALSE,
                       static_cast<DWORD>(GetWindowLongPtrW(window, GWL_EXSTYLE)));
    auto work = monitorWorkArea(window);
    reinterpret_cast<MINMAXINFO*>(value)->ptMinTrackSize = {
        std::min(bounds.right - bounds.left, work.right - work.left),
        std::min(bounds.bottom - bounds.top, work.bottom - work.top)};
}

// A panel inside the notch tells it the height its content needs, so the notch can fit around it.
constexpr UINT toolFitMessage = WM_APP + 91;
constexpr const wchar_t* toolFitProperty = L"Perch.Fit";

// Layout coordinates stay in DIPs. Only placement and scroll-to-focus convert to pixels.
class ResponsiveLayout {
    HWND window_ = nullptr;
    std::function<void()> relayout_;
    int dpi_ = 96, offset_ = 0, limit_ = 0, page_ = 0, wheel_ = 0, fit_ = 0;
    static constexpr UINT widthChanged = WM_APP + 0x3A1;
    static bool isClass(HWND child, const wchar_t* expected) {
        wchar_t name[40]{}; GetClassNameW(child, name, 40); return !_wcsicmp(name, expected);
    }
    static bool dateField(HWND child) { return isClass(child, DATETIMEPICK_CLASSW); }
    // Windows cannot color a date field. Draw it normally, then map its light pixels onto our colors.
    static bool paintDate(HWND child) {
        Palette palette; palette.update();
        if (palette.highContrast) return false;
        PAINTSTRUCT state{}; HDC target = BeginPaint(child, &state);
        RECT r{}; GetClientRect(child, &r);
        BITMAPINFO info{}; info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); info.bmiHeader.biWidth = r.right;
        info.bmiHeader.biHeight = -r.bottom; info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32;
        void* bits = nullptr; HDC dc = CreateCompatibleDC(target);
        HBITMAP bitmap = CreateDIBSection(target, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (bitmap) {
            auto old = SelectObject(dc, bitmap); fill(dc, r, RGB(255,255,255));
            DefSubclassProc(child, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT | PRF_ERASEBKGND);
            GdiFlush();
            COLORREF back = IsWindowEnabled(child) ? palette.surface : palette.disabledSurface;
            auto pixel = static_cast<BYTE*>(bits);
            for (int i = 0; i < r.right * r.bottom; ++i, pixel += 4) {
                COLORREF c = blend(palette.text, back, (pixel[2] * 77 + pixel[1] * 151 + pixel[0] * 28) / 65280.);
                pixel[0] = GetBValue(c); pixel[1] = GetGValue(c); pixel[2] = GetRValue(c);
            }
            // The outer frame belongs to the rounded field around this control.
            HBRUSH edge = CreateSolidBrush(back); FrameRect(dc, &r, edge); DeleteObject(edge);
            BitBlt(target, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY); SelectObject(dc, old); DeleteObject(bitmap);
        }
        DeleteDC(dc); EndPaint(child, &state); return true;
    }
    static LRESULT CALLBACK stepperProcedure(HWND stepper, UINT message, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
        if (message == WM_NCDESTROY) RemoveWindowSubclass(stepper, stepperProcedure, 43);
        Palette palette; if (message == WM_PAINT) palette.update();
        if (message != WM_PAINT || palette.highContrast) return DefSubclassProc(stepper, message, w, l);
        PAINTSTRUCT state{}; HDC target = BeginPaint(stepper, &state); RECT r{}; GetClientRect(stepper, &r);
        {
            Buffered buffer(target, r); fill(buffer.dc(), r, IsWindowEnabled(stepper) ? palette.surface : palette.disabledSurface);
            Gdiplus::Graphics graphics(buffer.dc()); graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            float unit = windowDpi(stepper) / 96.f, x = r.right / 2.f, y = r.bottom / 2.f;
            Gdiplus::Pen pen(color(palette.muted), 1.5f * unit);
            for (float side : {-1.f, 1.f}) {
                Gdiplus::PointF points[] = {{x - 3.5f * unit, y + side * 3.5f * unit}, {x, y + side * 7 * unit}, {x + 3.5f * unit, y + side * 3.5f * unit}};
                graphics.DrawLines(&pen, points, 3);
            }
        }
        EndPaint(stepper, &state); return 0;
    }
    // The hint Windows draws in an empty field is too faint, especially on dark backgrounds.
    static bool paintHint(HWND edit) {
        wchar_t hint[120]{};
        if (GetWindowTextLengthW(edit) || !SendMessageW(edit, 0x1502 /* EM_GETCUEBANNER */, reinterpret_cast<WPARAM>(hint), 120) || !*hint) return false;
        Palette palette; palette.update();
        PAINTSTRUCT state{}; HDC dc = BeginPaint(edit, &state); RECT r{}, text{}; GetClientRect(edit, &r);
        auto old = SelectObject(dc, reinterpret_cast<HFONT>(SendMessageW(edit, WM_GETFONT, 0, 0)));
        auto brush = reinterpret_cast<HBRUSH>(SendMessageW(GetParent(edit), WM_CTLCOLOREDIT, reinterpret_cast<WPARAM>(dc), reinterpret_cast<LPARAM>(edit)));
        if (brush) FillRect(dc, &r, brush);
        SendMessageW(edit, EM_GETRECT, 0, reinterpret_cast<LPARAM>(&text));
        SetBkMode(dc, TRANSPARENT); SetTextColor(dc, palette.muted);
        DrawTextW(dc, hint, -1, &text, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        SelectObject(dc, old); EndPaint(edit, &state); return true;
    }
    // Drop-down lists look like the other fields: quiet, rounded, with one chevron.
    static bool paintCombo(HWND combo) {
        Palette palette; palette.update();
        if (palette.highContrast || (GetWindowLongPtrW(combo, GWL_STYLE) & 3) != CBS_DROPDOWNLIST) return false;
        PAINTSTRUCT state{}; HDC target = BeginPaint(combo, &state); RECT r{}; GetClientRect(combo, &r);
        {
            Buffered buffer(target, r); HDC dc = buffer.dc(); float unit = windowDpi(combo) / 96.f;
            bool enabled = IsWindowEnabled(combo) != 0, focused = GetFocus() == combo;
            fill(dc, r, palette.canvas);
            rounded(dc, r, 8 * unit, enabled ? palette.surface : palette.disabledSurface, focused ? palette.accent : palette.line);
            if (focused) outlined(dc, r, 8 * unit, palette.accent, std::max(2.f, 2 * unit));
            RECT text = r; text.left += static_cast<int>(10 * unit); text.right -= static_cast<int>(28 * unit);
            label(dc, windowText(combo), text, reinterpret_cast<HFONT>(SendMessageW(combo, WM_GETFONT, 0, 0)), enabled ? palette.text : palette.muted);
            icon(dc, Icon::Chevron, r.right - 23 * unit, (r.bottom - 13 * unit) / 2, 13 * unit, palette.muted);
        }
        EndPaint(combo, &state); return true;
    }
    static void themeChild(HWND child) {
        if (GetPropW(child, L"Perch.Part")) return;
        Palette palette; palette.update();
        if (isClass(child, WC_COMBOBOXW) || isClass(child, WC_EDITW)) {
            SetWindowTheme(child, palette.dark ? L"DarkMode_CFD" : nullptr, nullptr);
            COMBOBOXINFO info{}; info.cbSize = sizeof(info);
            if (isClass(child, WC_COMBOBOXW) && GetComboBoxInfo(child, &info) && info.hwndList) themeScroll(info.hwndList, palette);
            if (GetWindowLongPtrW(child, GWL_STYLE) & WS_VSCROLL && isClass(child, WC_EDITW)) themeScroll(child, palette);
        } else if (isClass(child, WC_LISTVIEWW) || isClass(child, WC_LISTBOXW)) {
            themeScroll(child, palette);
            HWND header = isClass(child, WC_LISTVIEWW) ? ListView_GetHeader(child) : nullptr;
            if (header) SetWindowTheme(header, palette.dark ? L"DarkMode_ItemsView" : nullptr, nullptr);
        } else if (dateField(child)) {
            HWND stepper = FindWindowExW(child, nullptr, UPDOWN_CLASSW, nullptr);
            if (stepper) SetWindowSubclass(stepper, stepperProcedure, 43, 0);
        }
    }
    static void themeWindow(HWND window) {
        Palette palette; palette.update(); themeFrame(window, palette); themeScroll(window, palette);
        for (HWND child = GetWindow(window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) themeChild(child);
    }
    static LRESULT CALLBACK childProcedure(HWND child, UINT message, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data) {
        auto self = reinterpret_cast<ResponsiveLayout*>(data);
        if (GetPropW(child, L"Perch.Part")) { // the compact parts draw themselves
            if (message == WM_NCDESTROY) RemoveWindowSubclass(child, childProcedure, 42);
            return DefSubclassProc(child, message, w, l);
        }
        if (message == WM_PAINT && dateField(child) && paintDate(child)) return 0;
        if (message == WM_PAINT && isClass(child, WC_EDITW) && paintHint(child)) return 0;
        if (message == WM_PAINT && isClass(child, WC_COMBOBOXW) && paintCombo(child)) return 0;
        if (message == WM_NOTIFY && reinterpret_cast<NMHDR*>(l)->code == NM_CUSTOMDRAW && reinterpret_cast<NMHDR*>(l)->hwndFrom == ListView_GetHeader(child)) {
            // Windows keeps dark text on dark column titles.
            Palette palette; palette.update(); auto draw = reinterpret_cast<NMCUSTOMDRAW*>(l);
            if (palette.dark && draw->dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
            if (palette.dark && draw->dwDrawStage == CDDS_ITEMPREPAINT) { SetTextColor(draw->hdc, palette.text); return CDRF_DODEFAULT; }
        }
        LRESULT result = DefSubclassProc(child, message, w, l);
        if (message == WM_SETFOCUS) self->ensureVisible(child);
        // Windows draws the closed list directly in these cases.
        if ((message == WM_SETFOCUS || message == WM_KILLFOCUS || message == CB_SETCURSEL || message == WM_ENABLE || message == WM_LBUTTONUP || message == WM_MOUSEMOVE || message == WM_MOUSELEAVE || message == WM_COMMAND || message == WM_KEYDOWN) && isClass(child, WC_COMBOBOXW))
            InvalidateRect(child, nullptr, FALSE);
        if (message == WM_NCDESTROY) RemoveWindowSubclass(child, childProcedure, 42);
        return result;
    }
    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data) {
        auto self = reinterpret_cast<ResponsiveLayout*>(data);
        if (message == widthChanged) { if (self->relayout_) self->relayout_(); return 0; }
        if (message == WM_VSCROLL && !l) {
            int next = self->offset_;
            switch (LOWORD(w)) {
            case SB_LINEUP: next -= 36; break; case SB_LINEDOWN: next += 36; break;
            case SB_PAGEUP: next -= std::max(36, self->page_ - 36); break;
            case SB_PAGEDOWN: next += std::max(36, self->page_ - 36); break;
            case SB_TOP: next = 0; break; case SB_BOTTOM: next = self->limit_; break;
            case SB_THUMBTRACK: case SB_THUMBPOSITION: {
                SCROLLINFO info{}; info.cbSize = sizeof(info); info.fMask = SIF_TRACKPOS;
                GetScrollInfo(window, SB_VERT, &info); next = info.nTrackPos; break;
            }
            }
            self->scrollTo(next); return 0;
        }
        if (message == WM_MOUSEWHEEL && self->limit_) {
            self->wheel_ += static_cast<short>(HIWORD(w));
            UINT lines = 3; SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
            int distance = lines == WHEEL_PAGESCROLL ? std::max(36, self->page_ - 36) : static_cast<int>(lines) * 24;
            int steps = self->wheel_ / WHEEL_DELTA; self->wheel_ %= WHEEL_DELTA;
            self->scrollTo(self->offset_ - steps * distance); return 0;
        }
        LRESULT result = DefSubclassProc(window, message, w, l);
        if (message == WM_SETTINGCHANGE || message == WM_THEMECHANGED) { if (message == WM_SETTINGCHANGE) themeWindow(window); InvalidateRect(window, nullptr, TRUE); }
        if (message == WM_SIZE && w != SIZE_MINIMIZED) self->ensureVisible(GetFocus());
        if (message == WM_NCDESTROY) {
            RemoveWindowSubclass(window, procedure, 42); self->window_ = nullptr;
        }
        return result;
    }
public:
    void attach(HWND window, std::function<void()> relayout) {
        window_ = window; relayout_ = std::move(relayout);
        SetWindowSubclass(window, procedure, 42, reinterpret_cast<DWORD_PTR>(this));
        themeWindow(window);
        for (HWND child = GetWindow(window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
            SetWindowSubclass(child, childProcedure, 42, reinterpret_cast<DWORD_PTR>(this));
    }
    int begin(HWND window, int dpi, int minimumHeight) {
        dpi_ = dpi;
        if (fit_ != minimumHeight && GetWindowLongPtrW(window, GWL_STYLE) & WS_CHILD) {
            fit_ = minimumHeight;
            SetPropW(window, toolFitProperty, reinterpret_cast<HANDLE>(static_cast<INT_PTR>(fit_)));
            PostMessageW(GetParent(window), toolFitMessage, 0, reinterpret_cast<LPARAM>(window));
        }
        RECT client{}; GetClientRect(window, &client);
        page_ = MulDiv(client.bottom, 96, dpi);
        int height = std::max(page_, minimumHeight);
        limit_ = height - page_; offset_ = std::max(0, std::min(offset_, limit_));
        SCROLLINFO info{}; info.cbSize = sizeof(info);
        info.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
        info.nMax = height - 1; info.nPage = static_cast<UINT>(page_); info.nPos = offset_;
        SetScrollInfo(window, SB_VERT, &info, TRUE);
        // The bar appears only when needed. Lay out once more for the width it takes or leaves.
        RECT after{}; GetClientRect(window, &after);
        if (after.right != client.right) PostMessageW(window, widthChanged, 0, 0);
        return height;
    }
    int offset() const { return offset_; }
    void place(HWND child, int x, int y, int width, int height) const {
        RECT next{MulDiv(x, dpi_, 96), MulDiv(y - offset_, dpi_, 96),
            0, 0}, now{};
        // Both edges are rounded the same way, so neighbors keep their gap and nothing passes the end.
        next.right = std::max(1, MulDiv(x + width, dpi_, 96) - static_cast<int>(next.left)); next.bottom = std::max(1, MulDiv(y - offset_ + height, dpi_, 96) - static_cast<int>(next.top));
        GetWindowRect(child, &now); MapWindowPoints(nullptr, GetParent(child), reinterpret_cast<POINT*>(&now), 2);
        // Most controls keep their place while a window is resized. Leave those alone.
        if (now.left != next.left || now.top != next.top || now.right - now.left != next.right || now.bottom - now.top != next.bottom)
            MoveWindow(child, next.left, next.top, next.right, next.bottom, TRUE);
    }
    void scrollTo(int next) {
        next = std::max(0, std::min(next, limit_));
        if (next != offset_) { offset_ = next; relayout_(); }
    }
    void ensureVisible(HWND child) {
        if (!child || !window_ || !IsChild(window_, child) || !IsWindowVisible(child)) return;
        RECT bounds{}, client{}; GetWindowRect(child, &bounds); GetClientRect(window_, &client);
        MapWindowPoints(nullptr, window_, reinterpret_cast<POINT*>(&bounds), 2);
        int margin = MulDiv(8, dpi_, 96);
        // Large lists retain their own scrolling; show their top when taller than the viewport.
        int delta = bounds.top < margin ? bounds.top - margin :
            bounds.bottom > client.bottom - margin ? std::min(bounds.top - margin, bounds.bottom - client.bottom + margin) : 0;
        if (delta) scrollTo(offset_ + MulDiv(delta, 96, dpi_));
    }
};
} }
