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

// Short cross-fades for buttons as the pointer enters and leaves.
class HoverFade {
    struct Item {HWND window;double value;bool on;};
    std::vector<Item> items_;
    double last_=0;
    bool step();
public:
    ~HoverFade(){Motion::shared().stop(this);}
    void set(HWND window,bool on);
    double value(HWND window) const;
};
} }
