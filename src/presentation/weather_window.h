#pragma once
#include "panel.h"
#include "../domain/weather.h"
#include <functional>

namespace dayapp {
// The weather for the prayer city, from Open-Meteo, once turned on.
class WeatherWindow : public ui::Panel {
public:
    struct Options { bool on = false, fahrenheit = false, inNotch = false; };
    struct View { Weather weather; std::wstring place, error, today; bool fetching = false; };
    WeatherWindow(Options& options, std::function<void(int)> changed); // changed(id of the control)
    void update(const View& view);
private:
    enum { On = 1501, Fahrenheit, InNotch, Refresh, Now = 1510, Day = 1511 };
    static constexpr int days = 3;
    Options& options_;
    std::function<void(int)> changed_;
    View view_;
    HWND title_ = nullptr, on_ = nullptr, place_ = nullptr, now_ = nullptr, day_[days]{}, fahrenheit_ = nullptr, inNotch_ = nullptr, refresh_ = nullptr, status_ = nullptr;
    bool showing_ = false;

    void build() override;
    int arrange(int width) override;
    HWND first() override { return on_; }
    void opened() override { update(view_); }
    void command(int id, int code) override;
    bool draw(const DRAWITEMSTRUCT& item) override;
};
ui::Icon weatherIcon(int code, bool day);
}
