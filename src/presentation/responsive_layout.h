#pragma once
#include "../platform/windows_util.h"
#include <commctrl.h>
#include <algorithm>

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

inline void minimumClientSize(HWND window, LPARAM value, int dpi, int width, int height) {
    RECT bounds{0, 0, MulDiv(width, dpi, 96), MulDiv(height, dpi, 96)};
    AdjustWindowRectEx(&bounds, static_cast<DWORD>(GetWindowLongPtrW(window, GWL_STYLE)), FALSE,
                       static_cast<DWORD>(GetWindowLongPtrW(window, GWL_EXSTYLE)));
    auto work = monitorWorkArea(window);
    reinterpret_cast<MINMAXINFO*>(value)->ptMinTrackSize = {
        std::min(bounds.right - bounds.left, work.right - work.left),
        std::min(bounds.bottom - bounds.top, work.bottom - work.top)};
}

} }
