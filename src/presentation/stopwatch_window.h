#pragma once
#include "board.h"
#include "../domain/stopwatch.h"

namespace dayapp {
// Three laps at a time, the newest first. It keeps running while the notch is closed.
class StopwatchWindow : public ui::Board {
public:
    StopwatchWindow();
    bool running() const { return clock_.running(); }
    std::uint64_t elapsed() const;
private:
    enum { Toggle = 701, Lap, Reset, Copy, Export, Pause = 709 };
    static constexpr int shownLaps = 3;
    Stopwatch clock_;
    HWND card_ = nullptr, start_ = nullptr, pause_ = nullptr, lap_ = nullptr, reset_ = nullptr, laps_ = nullptr, copy_ = nullptr, export_ = nullptr;
    int top_ = 0; // the first lap shown, counted from the newest

    int count() const { return static_cast<int>(clock_.splits().size()); }
    std::pair<int, int> extremes() const; // the fastest and the slowest
    std::wstring mark(int lap) const;
    std::wstring report(wchar_t separator) const;
    void act(int id);
    void copyResults();
    void exportResults();
    void update();
    void make() override;
    Rows rows() const override { return {std::max(count(), 1), shownLaps}; }
    void compose(int from) override;
    HWND first() override { return clock_.running() ? lap_ : start_; }
    void opened() override { relayout(); update(); }
    void command(int id, int code) override { if (code == BN_CLICKED) act(id); }
    void timer(UINT_PTR) override { if (visible()) update(); }
    bool key(const MSG& message) override;
};
}
