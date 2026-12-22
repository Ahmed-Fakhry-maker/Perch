#pragma once
#include "panel.h"
#include <functional>

namespace dayapp {
// Turns Perch's bird on and shows what each of its moods means.
class BirdWindow : public ui::Panel {
public:
    struct Options { bool on = false, sleeps = true; };
    BirdWindow(Options& options, std::function<void(int)> changed);
    void update();
private:
    enum { On = 1701, Sleeps, Moods = 1710 };
    Options& options_;
    std::function<void(int)> changed_;
    HWND title_ = nullptr, on_ = nullptr, about_ = nullptr, moods_ = nullptr, sleeps_ = nullptr, status_ = nullptr;
    void build() override;
    int arrange(int width) override;
    HWND first() override { return on_; }
    void opened() override { update(); }
    void command(int id, int code) override;
    bool draw(const DRAWITEMSTRUCT& item) override;
};
}
