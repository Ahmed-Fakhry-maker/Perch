#pragma once
#include "board.h"
#include "../application/focus_timer.h"
#include <functional>

namespace dayapp {
// Focus sessions with breaks between them. The timer itself belongs to the main window.
class FocusWindow : public ui::Board {
public:
    struct Actions {
        std::function<FocusDurations()> durations; std::function<FocusDay()> today;
        std::function<void(TaskId, const std::wstring&, const FocusDurations&)> start;
        std::function<void()> changed; // paused, skipped or ended
    };
    FocusWindow(FocusTimer& timer, Actions actions);
    // The task the next session is for. Call before show(); nothing changes until it starts.
    void prepare(TaskId id, const std::wstring& title);
    void update();
private:
    enum { First = 3020, Second, End, Minutes };
    enum class State { Ready, Running, BreakTime, NextTime, Replace };
    FocusTimer& timer_;
    Actions do_;
    TaskId task_ = 0;
    std::wstring title_;
    bool waiting_ = false; // prepared for a task while a session is on
    HWND card_ = nullptr, ring_ = nullptr, first_ = nullptr, second_ = nullptr, end_ = nullptr, minutes_[3]{};
    State shown_ = State::Ready;

    State state() const;
    std::wstring big() const, line() const, hint() const;
    void begin();
    void make() override;
    void compose(int from) override;
    HWND first() override { return first_; }
    void opened() override;
    void command(int id, int code) override;
    bool key(const MSG& message) override;
};
}
