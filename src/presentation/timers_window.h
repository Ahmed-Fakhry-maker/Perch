#pragma once
#include "board.h"
#include "../domain/countdowns.h"
#include "../platform/keep_awake.h"
#include <functional>

namespace dayapp {
// What the countdown timers, the water reminders and keeping the computer awake share.
struct TimersState {
    Countdowns timers;
    WaterReminder water;
    KeepAwake awake;
    explicit TimersState(bool controlSystem) : awake(controlSystem) {}
};
// Up to eight countdown timers, two at a time beside the line that starts one.
class TimersWindow : public ui::Board {
public:
    TimersWindow(TimersState& state, std::function<void()> changed);
    void update(); // the times shown, while open
private:
    enum { Entry = 1001, Start = 1003, Quick = 1010, Pause = 1030, More = 1040, Stop = 1050 };
    static constexpr int most = static_cast<int>(Countdowns::limit), quick = 8;
    TimersState& state_;
    std::function<void()> changed_;
    HWND entry_ = nullptr, start_ = nullptr, quick_[quick]{}, empty_ = nullptr, card_[most]{}, pause_[most]{}, more_[most]{}, stop_[most]{};
    int shown_ = -1;

    int count() const { return static_cast<int>(state_.timers.all().size()); }
    int timerPages() const { return ui::compact::pages(count(), 2); }
    void make() override;
    Rows rows() const override;
    void compose(int from) override;
    HWND first() override { return entry_; }
    void opened() override { update(); }
    void command(int id, int code) override;
    bool key(const MSG& message) override;
    void add(const std::wstring& name, std::int64_t milliseconds);
};
// A glass of water every so often, within the hours chosen.
class WaterWindow : public ui::Board {
public:
    WaterWindow(TimersState& state, std::function<void()> changed);
    void update();
private:
    enum { Remind = 1060, Every, From, Until, Goal, Glass };
    TimersState& state_;
    std::function<void()> changed_;
    HWND card_ = nullptr, ring_ = nullptr, glass_ = nullptr, remind_ = nullptr, every_ = nullptr, from_ = nullptr, until_ = nullptr, goal_ = nullptr, about_ = nullptr;

    std::wstring next() const;
    void make() override;
    Rows rows() const override { return {2, 1}; }
    void compose(int from) override;
    HWND first() override { return glass_; }
    void opened() override { update(); }
    void command(int id, int code) override;
};
class AwakeWindow : public ui::Board {
public:
    AwakeWindow(TimersState& state, std::function<void()> changed);
    void update();
private:
    enum { For = 1070, Release = 1079, Screen = 1080 };
    static constexpr int choices = 6;
    TimersState& state_;
    std::function<void()> changed_;
    HWND card_ = nullptr, release_ = nullptr, for_[choices]{}, screen_ = nullptr;
    bool wasOn_ = false;

    void make() override;
    void compose(int from) override;
    HWND first() override { return state_.awake.on() ? release_ : for_[0]; }
    void opened() override { update(); }
    void command(int id, int code) override;
};
std::int64_t utcNowMs();
}
