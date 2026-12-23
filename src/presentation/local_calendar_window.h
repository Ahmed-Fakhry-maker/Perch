#pragma once
#include "board.h"
#include <functional>

namespace dayapp {
class GoogleClock;
// Two weeks with the Gregorian and the Hijri date in each cell. A second page has the clock and a date to type.
class LocalCalendarWindow : public ui::Board {
public:
    explicit LocalCalendarWindow(GoogleClock& clock);
    // useCurrentTime: follow today until a day is chosen. The chosen day keeps the time of `initial`.
    HWND show(HWND parent, SYSTEMTIME initial, std::function<void(SYSTEMTIME)> apply, bool useCurrentTime = false);
private:
    enum { DateField = 801, Today = 803, Apply, Go, Earlier, Later, Dates, SyncClock = 810, ForceWindows, FirstDay = 900 };
    static constexpr int days = 14;
    GoogleClock& clock_;
    std::function<void(SYSTEMTIME)> apply_;
    SYSTEMTIME initial_{};
    int selected_ = 0, today_ = 0, start_ = 0; // start_: the Sunday of the first week shown
    bool following_ = false, page_ = false, forTask_ = false;
    std::wstring time_, offset_, google_, windows_;
    HWND card_ = nullptr, weekdays_ = nullptr, cell_[days]{}, earlier_ = nullptr, later_ = nullptr, month_ = nullptr, use_ = nullptr, sync_ = nullptr;
    HWND date_ = nullptr, go_ = nullptr, clockCard_ = nullptr, force_ = nullptr, back_ = nullptr;

    void select(int day);
    void look(int start); // shows two weeks from this Sunday
    void months(int by);
    void describe();
    void tick();
    void make() override;
    Rows rows() const override { return {2, 1}; }
    void compose(int from) override;
    HWND first() override { return cell_[std::max(0, std::min(days - 1, selected_ - start_))]; }
    void opened() override;
    void command(int id, int code) override;
    void timer(UINT_PTR) override { tick(); }
    void wheel(int steps) override { if (page_) scrollTo(0); else look(start_ + 7 * steps); }
    bool key(const MSG& message) override;
    LRESULT message(UINT message, WPARAM w, LPARAM l, bool& handled) override;
};
}
