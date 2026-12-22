#pragma once
#include "panel.h"
#include "../domain/countdowns.h"
#include "../platform/keep_awake.h"
#include <functional>

namespace dayapp {
// Countdown timers, water reminders and keeping the computer awake.
class TimersWindow : public ui::Panel {
public:
    struct State {
        Countdowns timers;
        WaterReminder water;
        KeepAwake awake;
        explicit State(bool controlSystem) : awake(controlSystem) {}
    };
    TimersWindow(State& state, std::function<void()> changed);
    void update();     // the times shown, while open
    void focusWater(); // for "Water reminders"
    void focusAwake(); // for a click on "Staying awake"
private:
    enum { Name = 1001, Minutes, Start, Quick = 1010, Pause = 1030, More = 1040, Stop = 1050,
           Water = 1060, Every, From, Until, Goal, Glass, Awake = 1070, AwakeFor, Screen };
    static constexpr int rows = static_cast<int>(Countdowns::limit), quick = 7;
    State& state_;
    std::function<void()> changed_;
    HWND title_ = nullptr, name_ = nullptr, minutes_ = nullptr, start_ = nullptr, quick_[quick]{}, empty_ = nullptr;
    HWND row_[rows]{}, pause_[rows]{}, more_[rows]{}, stop_[rows]{};
    HWND waterTitle_ = nullptr, water_ = nullptr, every_ = nullptr, from_ = nullptr, until_ = nullptr, fromLabel_ = nullptr, untilLabel_ = nullptr;
    HWND goalLabel_ = nullptr, goal_ = nullptr, glasses_ = nullptr, glass_ = nullptr;
    HWND awakeTitle_ = nullptr, awake_ = nullptr, awakeFor_ = nullptr, screen_ = nullptr, awakeStatus_ = nullptr, status_ = nullptr;
    int shown_ = -1; // timer rows laid out

    void build() override;
    int arrange(int width) override;
    HWND first() override { return name_; }
    void opened() override;
    void command(int id, int code) override;
    bool key(const MSG& message) override;
    bool primary(int id) const override { return id == Start; }
    bool draw(const DRAWITEMSTRUCT& item) override;
    void startTimer(std::int64_t milliseconds);
    void chosen(int id);
    void applyAwake();
    void showWater();
    void showAwake();
};
std::int64_t utcNowMs();
}
