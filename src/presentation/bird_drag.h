#pragma once
#include "bird.h"

namespace dayapp {
// The bird while it is dragged between the notch and the dock: a small window that follows the pointer.
// It never takes a click, so the window underneath still sees where the pointer goes.
class BirdDrag {
    HWND window_ = nullptr;
    BirdMood mood_ = BirdMood::Perched;
    int size_ = 40;
    void draw();
public:
    BirdDrag() = default;
    BirdDrag(const BirdDrag&) = delete;
    BirdDrag& operator=(const BirdDrag&) = delete;
    ~BirdDrag();
    void begin(BirdMood mood, int dpi);
    void follow(POINT screen); // the pointer, in screen pixels
    void end();
    bool active() const { return window_ && IsWindowVisible(window_); }
};
}
