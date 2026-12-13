#pragma once
#include "../platform/windows_util.h"
#include <commctrl.h>
#include <algorithm>
#include <climits>
#include <functional>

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

// Layout coordinates stay in DIPs. Only placement and scroll-to-focus convert to pixels.
// Keep the scrollbar gutter reserved so wrapping never oscillates near a breakpoint.
class ResponsiveLayout {
    HWND window_ = nullptr;
    std::function<void()> relayout_;
    int dpi_ = 96, offset_ = 0, limit_ = 0, page_ = 0, wheel_ = 0;
    static LRESULT CALLBACK childProcedure(HWND child, UINT message, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data) {
        auto self = reinterpret_cast<ResponsiveLayout*>(data);
        LRESULT result = DefSubclassProc(child, message, w, l);
        if (message == WM_SETFOCUS) self->ensureVisible(child);
        if (message == WM_NCDESTROY) RemoveWindowSubclass(child, childProcedure, 42);
        return result;
    }
    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data) {
        auto self = reinterpret_cast<ResponsiveLayout*>(data);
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
        for (HWND child = GetWindow(window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
            SetWindowSubclass(child, childProcedure, 42, reinterpret_cast<DWORD_PTR>(this));
    }
    int begin(HWND window, int dpi, int minimumHeight) {
        dpi_ = dpi;
        RECT client{}; GetClientRect(window, &client);
        page_ = MulDiv(client.bottom, 96, dpi);
        int height = std::max(page_, minimumHeight);
        limit_ = height - page_; offset_ = std::max(0, std::min(offset_, limit_));
        SCROLLINFO info{}; info.cbSize = sizeof(info);
        info.fMask = SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL;
        info.nMax = height - 1; info.nPage = static_cast<UINT>(page_); info.nPos = offset_;
        SetScrollInfo(window, SB_VERT, &info, TRUE);
        return height;
    }
    int offset() const { return offset_; }
    void place(HWND child, int x, int y, int width, int height) const {
        MoveWindow(child, MulDiv(x, dpi_, 96), MulDiv(y - offset_, dpi_, 96),
                   MulDiv(std::max(1, width), dpi_, 96), MulDiv(std::max(1, height), dpi_, 96), TRUE);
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
