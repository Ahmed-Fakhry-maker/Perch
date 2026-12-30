#pragma once
#include "board.h"
#include <functional>

namespace dayapp {
// Turns Perch's bird on and shows what each of its moods means.
class BirdWindow : public ui::Board {
public:
    struct Options { bool on = false, sleeps = true, onDock = false; };
    BirdWindow(Options& options, std::function<void(int)> changed);
    void update();
private:
    enum { On = 1701, Sleeps, OnDock };
    static constexpr int moods = 5;
    Options& options_;
    std::function<void(int)> changed_;
    HWND on_ = nullptr, sleeps_ = nullptr, dock_ = nullptr, about_ = nullptr, mood_[moods]{};
    void make() override;
    Rows rows() const override { return {2, 1}; }
    void compose(int from) override;
    HWND first() override { return on_; }
    void opened() override { scrollTo(0); update(); }
    void command(int id, int code) override;
};
}
