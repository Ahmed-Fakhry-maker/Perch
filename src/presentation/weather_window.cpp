#include "weather_window.h"

namespace dayapp {
using ui::Canvas; using ui::Icon; using ui::Type;
using Look = ui::Parts::Look;
ui::Icon weatherIcon(int code, bool day) {
    if (code == 0 || code == 1) return day ? ui::Icon::Sunny : ui::Icon::ClearNight;
    return rainy(code) ? ui::Icon::Rain : ui::Icon::Cloud;
}
WeatherWindow::WeatherWindow(Options& options, std::function<void(int)> changed)
    : Board(L"Perch.Weather", L"Weather"), options_(options), changed_(std::move(changed)) {}
void WeatherWindow::make() {
    now_ = parts.picture(L"", [this](Canvas& c) {
        c.card();
        if (!ready()) {
            bool city = !view_.place.empty(); double right = c.width - 14;
            c.icon(Icon::Cloud, 16, 16, 20, c.accent());
            c.text(!city ? L"No city yet" : view_.fetching ? L"Asking Open-Meteo\u2026" : L"No forecast yet", 48, 14, right, Type::Body, c.text());
            c.lines(!city ? L"Choose your city in Prayer times first. The weather uses the same one." : view_.error.empty() ? L"The forecast for " + cityName() + L" appears here." : view_.error, 16, 46, right, 2, 18, Type::Small, c.muted()); return;
        }
        const auto& n = view_.weather.now; bool f = options_.fahrenheit;
        c.icon(weatherIcon(n.code, n.day), 16, 14, 22, c.accent()); c.text(temperatureText(n.temperature, f), 50, 8, c.width - 10, Type::Huge, c.text());
        c.text(weatherWords(n.code) + L" in " + cityName(), 16, 48, c.width - 10, Type::Small, c.text());
        c.text(L"Feels like " + temperatureText(n.feels, f) + L", wind " + windText(n.wind, f), 16, 66, c.width - 10, Type::Small, c.muted());
    });
    for (int i = 0; i < days; ++i) day_[i] = parts.picture(L"", [this, i](Canvas& c) {
        c.card(); if (i >= static_cast<int>(view_.weather.days.size())) return;
        const auto& d = view_.weather.days[i]; bool f = options_.fahrenheit;
        c.text(dayName(d.date, view_.today), 4, 10, c.width - 4, Type::Small, c.muted(), Canvas::Side::Center);
        c.icon(weatherIcon(d.code, true), c.width / 2. - 10, 35, 20, c.accent());
        c.text(temperatureText(d.high, f) + L" / " + temperatureText(d.low, f), 4, 66, c.width - 4, Type::Small, c.text(), Canvas::Side::Center);
    });
    refresh_ = parts.action(Refresh, L"Refresh", Look::Secondary);
    unit_ = parts.press(Fahrenheit, L"", [this](Canvas& c) {
        bool f = options_.fahrenheit; c.card(false, ui::compact::rowRadius);
        c.text(L"Celsius", 14, 13, c.width - 60, f ? Type::Small : Type::SmallStrong, f ? c.muted() : c.accent());
        c.text(L"Fahr.", 60, 13, c.width - 14, f ? Type::SmallStrong : Type::Small, f ? c.accent() : c.muted(), Canvas::Side::Right);
    });
    inNotch_ = parts.toggle(InNotch, Icon::NotchWeather, L"Show in the closed notch", options_.inNotch); on_ = parts.toggle(On, Icon::Cloud, L"Weather", options_.on);
    about_ = parts.picture(L"", [this](Canvas& c) {
        c.card(); c.icon(Icon::Info, 16, 14, 20, c.accent()); c.text(L"From Open-Meteo", 46, 13, c.width - 14, Type::Body, c.text());
        c.lines(L"Perch sends the location of your prayer city about every half hour. No account or key is needed.", 16, 45, c.width - 14, 2, 18, Type::Small, c.muted());
    });
    parts.title(about_, L"From Open-Meteo. Perch sends the location of your prayer city about every half hour. No account or key is needed.");
    intro_ = parts.picture(L"Weather for your prayer city. When on, Perch sends the location of that city to Open-Meteo about every half hour. No account or key is needed.", [](Canvas& c) {
        c.card(); c.icon(Icon::Cloud, 16, 14, 20, c.accent()); c.text(L"Weather for your prayer city", 46, 13, c.width - 14, Type::Body, c.text());
        c.lines(L"When on, Perch sends the location of that city to Open-Meteo about every half hour. No account or key is needed.", 16, 45, c.width - 14, 2, 18, Type::Small, c.muted());
    });
    turnOn_ = parts.action(TurnOn, L"Turn on weather", Look::Primary);
}
void WeatherWindow::compose(int from) {
    if (!options_.on) { put(intro_, 0, 0, 552, 96); put(turnOn_, 560, 26, 160, 44); return; }
    if (from) { put(on_, 0, 0, 264, 44); put(inNotch_, 0, 52, 264, 44); put(about_, 272, 0, 448, 96); return; }
    put(now_, 0, 0, ready() ? 264 : 582, 96); int shown = ready() ? std::min(days, static_cast<int>(view_.weather.days.size())) : 0;
    for (int i = 0; i < shown; ++i) put(day_[i], 272 + 106 * i, 0, 98, 96);
    put(refresh_, 590, 0, 130, 44); put(unit_, 590, 52, 130, 44);
}
void WeatherWindow::update(const View& view) {
    view_ = view;
    if (!window_) return;
    parts.turn(on_, options_.on); parts.turn(inNotch_, options_.inNotch);
    parts.title(unit_, options_.fahrenheit ? L"Fahrenheit and miles. Change to Celsius" : L"Celsius and kilometers. Change to Fahrenheit");
    relayout(); EnableWindow(refresh_, !view_.fetching);
    const auto& n = view_.weather.now; bool f = options_.fahrenheit;
    parts.title(now_, ready() ? temperatureText(n.temperature, f) + L", " + weatherWords(n.code) + L" in " + cityName() + L". Feels like " + temperatureText(n.feels, f) + L", wind " + windText(n.wind, f)
        : view_.place.empty() ? L"No city yet. Choose your city in Prayer times first." : view_.fetching ? L"Asking Open-Meteo" : L"No forecast yet. " + view_.error);
    for (int i = 0; i < days && i < static_cast<int>(view_.weather.days.size()); ++i) {
        const auto& d = view_.weather.days[i];
        parts.title(day_[i], dayName(d.date, view_.today) + L", " + weatherWords(d.code) + L", " + temperatureText(d.high, f) + L" to " + temperatureText(d.low, f) + (d.rain > 0 ? L", rain " + number(d.rain) + L"%" : L""));
        parts.tip(day_[i], weatherWords(d.code) + (d.rain > 0 ? L", rain " + number(d.rain) + L"%" : L""));
    }
    for (HWND c : {now_, day_[0], day_[1], day_[2], unit_}) parts.redraw(c);
    if (ready() && visible() && !view_.error.empty()) say(view_.error, true); // the last forecast stays in view
}
void WeatherWindow::command(int id, int code) {
    if (code != BN_CLICKED) return;
    if (id == On) options_.on = ui::Parts::on(on_);
    else if (id == TurnOn) { options_.on = true; id = On; }
    else if (id == Fahrenheit) options_.fahrenheit = !options_.fahrenheit;
    else if (id == InNotch) options_.inNotch = ui::Parts::on(inNotch_);
    else if (id != Refresh) return;
    changed_(id); update(view_);
    if (id == On && options_.on) SetFocus(refresh_);
}
}
