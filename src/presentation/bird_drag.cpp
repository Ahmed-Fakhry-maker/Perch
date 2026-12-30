#include "bird_drag.h"

namespace dayapp {
namespace {
const wchar_t* dragClass = L"Perch.BirdDrag";
}
BirdDrag::~BirdDrag() { if (window_) DestroyWindow(window_); }
void BirdDrag::begin(BirdMood mood, int dpi) {
    mood_ = mood == BirdMood::Off ? BirdMood::Perched : mood;
    size_ = MulDiv(40, dpi > 0 ? dpi : 96, 96);
    if (!window_) {
        static bool registered = [] {
            WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.hInstance = GetModuleHandleW(nullptr); wc.lpfnWndProc = DefWindowProcW;
            wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.lpszClassName = dragClass;
            return RegisterClassExW(&wc) != 0 || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
        }();
        if (!registered) return;
        window_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT, dragClass, L"",
                                  WS_POPUP, 0, 0, size_, size_, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!window_) return;
    }
    POINT at{}; GetCursorPos(&at);
    follow(at);
    draw();
    ShowWindow(window_, SW_SHOWNOACTIVATE);
}
void BirdDrag::follow(POINT screen) {
    if (!window_) return;
    POINT at{screen.x - size_ / 2, screen.y - size_ / 2};
    SetWindowPos(window_, HWND_TOPMOST, at.x, at.y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
}
void BirdDrag::draw() {
    BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth = size_; bi.bmiHeader.biHeight = -size_;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC screen = GetDC(nullptr), memory = CreateCompatibleDC(screen);
    HBITMAP surface = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (surface) {
        HGDIOBJ old = SelectObject(memory, surface);
        {
            Gdiplus::Bitmap canvas(size_, size_, size_ * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(bits));
            Gdiplus::Graphics g(&canvas);
            ui::Palette p; p.update();
            float s = size_ * .8f;
            drawBird(g, (size_ - s) / 2, (size_ - s) / 2, s, mood_, p.accent, p.accentText, p.accent); // as on the notch
        }
        RECT r{}; GetWindowRect(window_, &r);
        POINT at{r.left, r.top}, origin{0, 0}; SIZE size{size_, size_};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UpdateLayeredWindow(window_, screen, &at, &size, memory, &origin, 0, &blend, ULW_ALPHA);
        SelectObject(memory, old); DeleteObject(surface);
    }
    DeleteDC(memory); ReleaseDC(nullptr, screen);
}
void BirdDrag::end() { if (window_) ShowWindow(window_, SW_HIDE); }
}
