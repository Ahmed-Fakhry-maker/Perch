#pragma once
#include "board.h"
#include "../platform/power_control.h"
#include <cstdint>

namespace dayapp {
// Shuts the computer down or restarts it at a chosen time, while Perch runs.
class PowerWindow : public ui::Board {
public:
    PowerWindow();
    void cancelForExit() { if (schedule_.active()) cancel(); }
    bool scheduled() const { return schedule_.active(); }
    bool restart() const { return schedule_.action() == PowerAction::Restart; }
    std::int64_t due() const { return schedule_.due(); }
private:
    enum { Shutdown = 801, Date, Time, Schedule, CancelSchedule, Restart };
    enum class State { Ready, Missed, Started };
    static constexpr int days = 60; // how far ahead a day can be chosen
    WindowsPowerGateway gateway_;
    PowerSchedule schedule_{gateway_};
    State state_ = State::Ready;
    int firstDay_ = 0;              // the first in the list of days: today, when it was made
    HWND shutdown_ = nullptr, restart_ = nullptr, date_ = nullptr, time_ = nullptr, start_ = nullptr, cancel_ = nullptr, card_ = nullptr, about_ = nullptr;

    void make() override;
    Rows rows() const override { return {2, 1}; }
    void compose(int from) override;
    HWND first() override { return schedule_.active() ? cancel_ : ui::Parts::on(restart_) ? restart_ : shutdown_; }
    void opened() override;
    void command(int id, int code) override;
    void timer(UINT_PTR id) override;
    LRESULT message(UINT message, WPARAM w, LPARAM l, bool& handled) override;
    void setTime(std::int64_t when);
    SYSTEMTIME chosen() const;
    void start();
    void cancel();
    void update();
    void describe(std::wstring& title, std::wstring& first, std::wstring& second) const;
};
}
