#include "../src/presentation/responsive_layout.h"
#include <iostream>

namespace {
int checks = 0;
void expect(bool ok, const char* message) {
    ++checks; if (!ok) throw std::runtime_error(message);
}
RECT childRect(HWND window, HWND child) {
    RECT r{}; GetWindowRect(child, &r);
    MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&r), 2); return r;
}
}
int main() {
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_STANDARD_CLASSES}; InitCommonControlsEx(&controls);
    WNDCLASSW wc{}; wc.lpfnWndProc = DefWindowProcW; wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"Perch.ResponsiveLayoutTest"; RegisterClassW(&wc);
    HWND window = CreateWindowW(wc.lpszClassName, L"Layout test", WS_OVERLAPPEDWINDOW | WS_VSCROLL,
                                0, 0, 460, 340, nullptr, nullptr, wc.hInstance, nullptr);
    if (!window) return 1;
    try {
        HWND top = CreateWindowW(L"BUTTON", L"First action", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                  0, 0, 0, 0, window, nullptr, wc.hInstance, nullptr);
        HWND bottom = CreateWindowW(L"BUTTON", L"Last action", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                     0, 0, 0, 0, window, nullptr, wc.hInstance, nullptr);
        dayapp::ui::ResponsiveLayout view;
        int dpi = 96, minimumHeight = 900, layouts = 0;
        auto layout = [&] {
            ++layouts; view.begin(window, dpi, minimumHeight);
            view.place(top, 24, 24, 180, 36); view.place(bottom, 24, 840, 180, 36);
        };
        view.attach(window, layout);
        for (int scale : {96, 144, 192}) {
            dpi = scale; layout();
            expect(childRect(window, top).left == MulDiv(24, dpi, 96), "DPI-scaled left edge");
            expect(childRect(window, bottom).bottom > 0, "positive child height");
            SendMessageW(window, WM_VSCROLL, SB_BOTTOM, 0);
            RECT client{}; GetClientRect(window, &client);
            auto bounds = childRect(window, bottom);
            expect(bounds.bottom <= client.bottom, "bottom action reachable at every DPI");
            expect(bounds.top >= 0, "bottom action fully visible");
            SCROLLINFO info{}; info.cbSize = sizeof(info); info.fMask = SIF_ALL; GetScrollInfo(window, SB_VERT, &info);
            expect(info.nPos == info.nMax - static_cast<int>(info.nPage) + 1, "thumb agrees with layout offset");
            SendMessageW(window, WM_VSCROLL, SB_TOP, 0);
            expect(view.offset() == 0, "scroll to top");
            SendMessageW(window, WM_VSCROLL, SB_PAGEDOWN, 0);
            expect(view.offset() > 0, "page scrolling");
            view.scrollTo(1000000); expect(view.offset() < 900, "clamp lower boundary");
            view.scrollTo(-1000000); expect(view.offset() == 0, "clamp upper boundary");
            int before = layouts;
            SendMessageW(window, WM_MOUSEWHEEL, MAKEWPARAM(0, -WHEEL_DELTA / 2), 0);
            expect(layouts == before, "accumulate high resolution wheel input");
            SendMessageW(window, WM_MOUSEWHEEL, MAKEWPARAM(0, -WHEEL_DELTA / 2), 0);
            expect(layouts > before, "scroll after a full wheel notch");
        }
        dpi = 96; layout(); ShowWindow(window, SW_SHOWNOACTIVATE);
        view.ensureVisible(bottom);
        RECT client{}; GetClientRect(window, &client);
        expect(childRect(window, bottom).bottom <= client.bottom, "keyboard focus scrolls action into view");
        view.ensureVisible(top); expect(view.offset() == 16, "keyboard focus returns to first action with margin");
        // Growing a short page must clear any stale scroll offset.
        minimumHeight = 100; layout(); expect(view.offset() == 0, "growing viewport clamps stale offset");
        expect(layouts > 20, "scroll actions request relayout");
        DestroyWindow(window);
        std::cout << "PASS: " << checks << " responsive layout checks (96/144/192 DPI, scrolling, focus, resize).\n";
        return 0;
    } catch (const std::exception& error) {
        DestroyWindow(window); std::cerr << "FAIL: " << error.what() << '\n'; return 1;
    }
}
