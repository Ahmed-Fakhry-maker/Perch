#pragma once
#include "notch_presenter.h"
#include <cstdint>

namespace dayapp {
// What brings a notch that stepped aside back for a moment: what the bird is alarmed by too.
inline bool worthSeeing(const NotchSnapshot& s) {
    return s.duePreview || (s.power && s.powerSeconds <= 60) || firstExtra(s, ExtraLevel::Urgent) != nullptr;
}
// A window that may cover the closed notch, as Windows reports it now.
struct CoverCandidate {
    bool usable = false;     // visible, not minimized, not cloaked, not Perch's own, not the desktop or a menu
    bool sameScreen = false; // on the screen the notch is on
    long left = 0, top = 0, right = 0, bottom = 0;
};
inline bool meets(const CoverCandidate& w, long left, long top, long right, long bottom) {
    return w.usable && w.sameScreen && w.left < right && left < w.right && w.top < bottom && top < w.bottom;
}
// Which window covers the notch. The window in use decides on the notch's screen. A window in use elsewhere, the
// desktop or Perch itself changes nothing, so the last cover holds until it moves away, closes or is minimized.
// Handles are plain numbers here, so the rule can be tested without windows.
inline std::uintptr_t chooseCover(std::uintptr_t front, const CoverCandidate& frontNow, std::uintptr_t last, const CoverCandidate& lastNow,
                                  long left, long top, long right, long bottom) {
    if (front && frontNow.usable && frontNow.sameScreen) return meets(frontNow, left, top, right, bottom) ? front : 0;
    return last && meets(lastNow, left, top, right, bottom) ? last : 0;
}
// "Hide behind windows": while a window covers the closed notch, the notch steps aside. Resting the pointer on a
// thin strip at the top edge brings it back, and it leaves again a moment after the pointer does. A click on the
// strip goes to the window underneath, and the strip stays away for a moment so the next clicks do too.
// Times are milliseconds from any steady clock.
class NotchTuck {
    bool enabled_ = false, covered_ = false, back_ = false;
    std::uint64_t revealAt_ = 0, leaveAt_ = 0, restUntil_ = 0;
    void reset() { back_ = false; revealAt_ = leaveAt_ = restUntil_ = 0; }
public:
    enum : std::uint64_t { revealDelay = 120, leaveDelay = 500, restDelay = 800 };
    void setEnabled(bool on) { if (on != enabled_) { enabled_ = on; reset(); } }
    // A newly covered notch leaves at once, unless it is in use.
    void setCovered(bool covered) { if (covered != covered_) { covered_ = covered; reset(); } }
    bool covered() const { return enabled_ && covered_; }
    // onStrip: the pointer rests on the strip. inUse: the pointer is on the notch, or the notch is open or takes a drop.
    void update(bool onStrip, bool inUse, std::uint64_t now) {
        if (!covered()) { reset(); return; }
        if (inUse) { back_ = true; revealAt_ = leaveAt_ = 0; return; }
        if (back_) {
            if (!leaveAt_) leaveAt_ = now + leaveDelay;
            else if (now >= leaveAt_) { back_ = false; leaveAt_ = 0; }
            return;
        }
        if (!onStrip || now < restUntil_) { revealAt_ = 0; return; }
        if (!revealAt_) revealAt_ = now + revealDelay;
        else if (now >= revealAt_) { back_ = true; revealAt_ = 0; }
    }
    // Something worth seeing: the notch shows for a while, longer if the pointer comes to it.
    void peek(std::uint64_t now, std::uint64_t length) {
        if (!covered()) return;
        back_ = true; revealAt_ = 0;
        if (leaveAt_ < now + length) leaveAt_ = now + length;
    }
    void passedClick(std::uint64_t now) { restUntil_ = now + restDelay; revealAt_ = 0; }
    bool away() const { return covered() && !back_; }
    bool stripShown(std::uint64_t now) const { return away() && now >= restUntil_; }
    // True while a time is running out, so the caller keeps checking the pointer. Otherwise the strip waits for it.
    bool waiting(std::uint64_t now) const { return covered() && (back_ || revealAt_ || now < restUntil_); }
};
}
