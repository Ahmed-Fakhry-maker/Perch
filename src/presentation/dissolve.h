#pragma once
#include "../platform/windows_util.h"
#include "motion.h"

namespace dayapp { namespace ui {
// Fades from what a window shows now to what it shows next. A picture of the old content lies over the window
// and becomes transparent, so text and icons that stay the same do not blink. Clicks go through it.
class Dissolve {
    HWND veil_ = nullptr, owner_ = nullptr;
    HDC dc_ = nullptr;
    HBITMAP bitmap_ = nullptr;
    HGDIOBJ old_ = nullptr;
    RECT area_{};
    static constexpr double length = 140;
    void release() {
        if (veil_) DestroyWindow(veil_);
        if (dc_) { SelectObject(dc_, old_); DeleteDC(dc_); }
        if (bitmap_) DeleteObject(bitmap_);
        veil_ = nullptr; dc_ = nullptr; bitmap_ = nullptr;
    }
    bool blend(double opacity) {
        BLENDFUNCTION mix{AC_SRC_OVER, 0, static_cast<BYTE>(std::lround(std::max(0., std::min(1., opacity)) * 255)), 0};
        POINT at{area_.left, area_.top}, origin{}; SIZE size{area_.right - area_.left, area_.bottom - area_.top};
        return UpdateLayeredWindow(veil_, nullptr, &at, &size, dc_, &origin, 0, &mix, ULW_ALPHA) != FALSE;
    }
public:
    Dissolve() = default;
    ~Dissolve() { stop(); }
    Dissolve(const Dissolve&) = delete;
    Dissolve& operator=(const Dissolve&) = delete;
    // Remembers what the window shows. Call before it changes.
    bool capture(HWND window) {
        stop();
        if (!IsWindowVisible(window) || !GetWindowRect(window, &area_)) return false;
        int width = area_.right - area_.left, height = area_.bottom - area_.top;
        // Without WS_CLIPCHILDREN, so the controls are in the picture too.
        HDC source = GetDCEx(window, nullptr, DCX_CACHE);
        if (!source) return false;
        owner_ = window; dc_ = CreateCompatibleDC(source); bitmap_ = CreateCompatibleBitmap(source, width, height);
        bool ready = dc_ && bitmap_;
        if (ready) { old_ = SelectObject(dc_, bitmap_); ready = BitBlt(dc_, 0, 0, width, height, source, 0, 0, SRCCOPY) != FALSE; }
        ReleaseDC(window, source);
        if (!ready) { if (dc_ && !old_) { DeleteDC(dc_); dc_ = nullptr; } release(); }
        return ready;
    }
    // Lays the picture over the window, which may now have drawn anything, and fades it out.
    void start() {
        if (!dc_) return;
        veil_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"STATIC", L"", WS_POPUP,
            area_.left, area_.top, area_.right - area_.left, area_.bottom - area_.top, owner_, nullptr, GetModuleHandleW(nullptr), nullptr);
        HRGN shape = CreateRectRgn(0, 0, 0, 0);
        if (veil_ && GetWindowRgn(owner_, shape) != ERROR && SetWindowRgn(veil_, shape, FALSE)) shape = nullptr; // Windows owns it now
        if (shape) DeleteObject(shape);
        if (!veil_ || !blend(1)) { stop(); return; }
        ShowWindow(veil_, SW_SHOWNOACTIVATE);
        RedrawWindow(owner_, nullptr, nullptr, RDW_UPDATENOW | RDW_ALLCHILDREN);
        double begun = motionTime();
        Motion::shared().run(this, [this, begun] {
            double t = (motionTime() - begun) / length;
            if (t < 1 && blend(1 - easeOut(t))) return true;
            release(); return false;
        });
    }
    void stop() { Motion::shared().stop(this); release(); }
};
} }
