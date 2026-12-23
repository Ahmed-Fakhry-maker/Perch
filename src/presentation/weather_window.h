#pragma once
#include "board.h"
#include "../domain/weather.h"
#include <functional>

namespace dayapp {
// The weather for the prayer city, from Open-Meteo, once turned on.
class WeatherWindow : public ui::Board {
public:
    struct Options { bool on = false, fahrenheit = false, inNotch = false; };
    struct View { Weather weather; std::wstring place, error, today; bool fetching = false; };
    WeatherWindow(Options& options, std::function<void(int)> changed); // changed(id of the control)
    void update(const View& view);
private:
    enum { On = 1501, Fahrenheit, InNotch, Refresh, TurnOn };
    static constexpr int days = 3;
    Options& options_;
    std::function<void(int)> changed_;
    View view_;
    HWND now_ = nullptr, day_[days]{}, refresh_ = nullptr, unit_ = nullptr, inNotch_ = nullptr, on_ = nullptr, about_ = nullptr, intro_ = nullptr, turnOn_ = nullptr;

    std::wstring cityName() const { return view_.place.substr(0, view_.place.find(L',')); } // without its country
    bool ready() const { return options_.on && view_.weather.now.valid; }
    void make() override;
    Rows rows() const override { return {options_.on ? 2 : 1, 1}; }
    void compose(int from) override;
    HWND first() override { return options_.on ? refresh_ : turnOn_; }
    void opened() override { update(view_); }
    void command(int id, int code) override;
};
ui::Icon weatherIcon(int code, bool day);
}
