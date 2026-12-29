#pragma once
#include "panel.h"
#include <cmath>
#include <set>

namespace dayapp { namespace ui {
// A tool in the compact notch: one content row, 96 high. What does not fit goes on further pages, or in a list that
// scrolls, with one track at the right end for either. Controls that arrange() leaves out are hidden.
class Board : public Panel {
protected:
    using Panel::Panel;
    struct Rows { int total = 1, page = 1; };
    virtual void make() = 0;                             // creates the controls
    virtual Rows rows() const { return {}; }             // how much there is, and how much of it is in view at once
    virtual void compose(int from) = 0;                  // puts what is in view, starting at `from`, on a row 720 wide
    int from() const { return from_; }
    // As drawn in the design, 720 wide. A narrower row brings the parts closer together; squares stay square and
    // shrink with it. A wider row never makes a square taller than drawn, so it cannot reach the row below.
    void put(HWND control, double x, int y, double width, int height) {
        if (!control) return;
        auto at = [&](double value) { return static_cast<int>(std::lround(value * scale_)); };
        int left = at(x), right = at(x + width);
        if (width == height) {
            int side = std::min(right - left, height);
            left += (right - left - side) / 2; right = left + side; y += (height - side) / 2; height = side;
        }
        shown_.insert(control); place(control, left, y, right - left, height);
    }
    // A round button inside the right end of a field with that right edge, which must have a reserve of `inField`.
    static constexpr int inField = 40;
    void putInside(HWND control, double fieldRight, int y) {
        shown_.insert(control); place(control, static_cast<int>(std::lround(fieldRight * scale_)) - 38, y + 6, 32, 32);
    }
    void scrollTo(int next) {
        auto all = rows(); next = std::max(0, std::min(next, all.total - all.page));
        if (next == from_) return;
        from_ = next; relayout();
    }
    // The same as choosing the control, so a failure is shown in the notch.
    void run(int id) { SendMessageW(window_, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), reinterpret_cast<LPARAM>(window_)); }
    // Another page when there are several, and three lines of a list at once.
    void turn(int direction) { scrollTo(from_ + direction * rows().page); }
    void build() final { make(); track_ = parts.track(track, L"More"); }
    void arrange(int width) final {
        auto all = rows(); bool more = all.total > all.page;
        from_ = std::max(0, std::min(from_, all.total - all.page)); shown_.clear();
        scale_ = (more ? width - 16 : width) / static_cast<double>(designWidth);
        compose(from_);
        if (more) { shown_.insert(track_); place(track_, width - 8, 2, 8, compact::trackHeight); parts.scroll(track_, all.total, all.page, from_); }
        HWND focus = GetFocus(), stop = nullptr; bool lost = false;
        for (HWND c = GetWindow(window_, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
            bool show = shown_.count(c) != 0; auto style = GetWindowLongPtrW(c, GWL_STYLE);
            if (show && !stop && style & WS_TABSTOP && IsWindowEnabled(c)) stop = c;
            if (((style & WS_VISIBLE) != 0) == show) continue;
            if (!show && (c == focus || IsChild(c, focus))) lost = true;
            ShowWindow(c, show ? SW_SHOWNA : SW_HIDE);
        }
        paged();
        if (lost) SetFocus(stop ? stop : window_); // the keyboard never stays on something that is gone
    }
    void scrolled(HWND, int position) override { scrollTo(position); }
    LRESULT message(UINT message, WPARAM w, LPARAM l, bool& handled) override {
        (void)l;
        if (message == WM_MOUSEWHEEL) {
            wheel_ += static_cast<short>(HIWORD(w)); int steps = wheel_ / WHEEL_DELTA; wheel_ %= WHEEL_DELTA;
            if (steps) wheel(-steps);
            handled = true;
        }
        return 0;
    }
    virtual void paged() {} // the parts are placed; the ones in a list may stand for something else now
    virtual void wheel(int steps) { scrollTo(from_ + steps); }
    bool key(const MSG& message) override {
        if (message.wParam != VK_PRIOR && message.wParam != VK_NEXT) return false;
        auto all = rows(); if (all.total <= all.page) return false;
        turn(message.wParam == VK_NEXT ? 1 : -1); return true;
    }
private:
    enum { track = 9990 };
    static constexpr int designWidth = compact::notchWidth - 2 * compact::inset;
    int from_ = 0, wheel_ = 0;
    double scale_ = 1;
    HWND track_ = nullptr;
    std::set<HWND> shown_;
};
} }
