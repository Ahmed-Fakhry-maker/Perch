#pragma once
#include "../platform/windows_util.h"
#include <functional>
#include <vector>

namespace dayapp { namespace ui {
// Follows the Windows "show animations" setting. Callers jump to the end state when it is off.
bool motionEnabled();
// Monotonic milliseconds with sub-millisecond precision.
double preciseNow();
// Animation time in milliseconds. A late frame pauses it, so motion is delayed and never skipped.
double motionTime();
// Starts fast and settles gently.
double easeOut(double t);

// One shared frame clock, aligned with the display. It sleeps completely while nothing moves.
class Motion {
    struct Impl;
    Impl* impl_;
    Motion();
public:
    ~Motion();
    Motion(const Motion&)=delete;
    Motion& operator=(const Motion&)=delete;
    static Motion& shared();
    // Calls step once per display frame until it returns false. A new step replaces the owner's last one.
    void run(const void* owner,std::function<bool()> step);
    // Required before an owner is destroyed.
    void stop(const void* owner);
    bool running(const void* owner) const;
    bool idle() const;
};

// Short cross-fades for buttons as the pointer enters and leaves, or as they are turned on and off.
class HoverFade {
    struct Item {HWND window;double value;bool on;};
    std::vector<Item> items_;
    double last_=0,length_;
    bool step();
public:
    explicit HoverFade(double milliseconds=110):length_(milliseconds){}
    ~HoverFade(){Motion::shared().stop(this);}
    void set(HWND window,bool on);   // fades there
    void place(HWND window,bool on); // is there at once, as when a window first shows
    double value(HWND window) const;
};
// Whether the pointer is still inside a window's frame though Windows said it left. Over glass the notch's background
// color is see-through, and Windows hands the pointer to the window behind, which passes it on to the part under it.
// Another window in front, or another part of the same window, means it did leave.
bool pointerStillOver(HWND window);
// The deepest visible window inside a window at a point on the screen; the window itself when no part of it is there.
HWND partAt(HWND window,POINT screen);
} }
