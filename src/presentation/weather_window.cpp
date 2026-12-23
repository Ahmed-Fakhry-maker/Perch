#include "weather_window.h"

namespace dayapp {
ui::Icon weatherIcon(int code, bool day) {
    if (code == 0 || code == 1) return day ? ui::Icon::Sunny : ui::Icon::ClearNight;
    return rainy(code) ? ui::Icon::Rain : ui::Icon::Cloud;
}
WeatherWindow::WeatherWindow(Options& options, std::function<void(int)> changed)
    : Panel(L"Perch.Weather", L"Weather"), options_(options), changed_(std::move(changed)) {}

void WeatherWindow::build() {
    title_ = label(L"Weather", Font::Title);
    on_ = check(L"Show the weather for my prayer city", On, options_.on);
    place_ = label(L"", Font::Small);
    now_ = art(Now, L"Weather now");
    for (int i = 0; i < days; ++i) day_[i] = art(Day + i, L"Forecast");
    fahrenheit_ = check(L"Fahrenheit and miles per hour", Fahrenheit, options_.fahrenheit);
    inNotch_ = check(L"Show the temperature in the closed notch when nothing else is going on", InNotch, options_.inNotch);
    refresh_ = button(L"Refresh", Refresh);
    status_ = label(L"", Font::Small);
    useStatus(status_);
}
int WeatherWindow::arrange(int width) {
    int y = 8;
    place(title_, 0, y, width, 32); y += 42;
    place(on_, 0, y, width, 32); y += 36;
    place(place_, 0, y, width, 40); y += 48;
    showing_ = options_.on && view_.weather.now.valid;
    if (showing_) {
        place(now_, 0, y, width, 104); y += 112;
        for (int i = 0; i < days; ++i) if (i < static_cast<int>(view_.weather.days.size())) { place(day_[i], 0, y, width, 44); y += 50; }
        y += 6;
    }
    ShowWindow(now_, showing_ ? SW_SHOWNA : SW_HIDE);
    for (int i = 0; i < days; ++i) ShowWindow(day_[i], showing_ && i < static_cast<int>(view_.weather.days.size()) ? SW_SHOWNA : SW_HIDE);
    place(fahrenheit_, 0, y, width, 32); y += 36;
    place(inNotch_, 0, y, width, 40); y += 48;
    place(refresh_, 0, y, 160, 36); y += 46;
    place(status_, 0, y, width, 40);
    return y + 44;
}
void WeatherWindow::update(const View& view) {
    view_ = view;
    if (!window_) return;
    setChecked(on_, options_.on); setChecked(fahrenheit_, options_.fahrenheit); setChecked(inNotch_, options_.inNotch);
    EnableWindow(refresh_, options_.on && !view_.fetching); EnableWindow(inNotch_, options_.on);
    setText(place_, !options_.on ? L"Off. When on, Perch sends the location of your prayer city to Open-Meteo about every half hour. No account or key is needed."
                    : view_.place.empty() ? L"Choose your city in Prayer times first." : L"For " + view_.place + L", from Open-Meteo.");
    bool showing = options_.on && view_.weather.now.valid;
    if (showing != showing_ || showing) relayout();
    for (HWND art : {now_, day_[0], day_[1], day_[2]}) redraw(art);
    if (!view_.error.empty()) say(view_.error, true);
    else say(view_.fetching ? L"Asking Open-Meteo\u2026" : L"");
    if (showing) {
        const auto& n = view_.weather.now;
        setText(now_, temperatureText(n.temperature, options_.fahrenheit) + L", " + weatherWords(n.code)); // for screen readers
    }
}
bool WeatherWindow::draw(const DRAWITEMSTRUCT& item) {
    int id = static_cast<int>(item.CtlID);
    if (id != Now && (id < Day || id >= Day + days)) return false;
    HDC dc = item.hDC; RECT r = item.rcItem;
    ui::fill(dc, r, palette.canvas);
    ui::rounded(dc, r, static_cast<float>(px(10)), palette.surface, palette.line);
    const auto& w = view_.weather;
    bool f = options_.fahrenheit;
    if (id == Now) {
        const auto& n = w.now;
        float size = static_cast<float>(px(44));
        ui::icon(dc, weatherIcon(n.code, n.day), static_cast<float>(r.left + px(18)), static_cast<float>((r.top + r.bottom) / 2) - size / 2, size, palette.accent);
        RECT big = r; big.left += px(76); big.right = big.left + px(110);
        ui::label(dc, temperatureText(n.temperature, f), big, font(Font::Huge), palette.text);
        RECT words = r; words.left = big.right + px(6); words.right -= px(14); words.bottom = (r.top + r.bottom) / 2 + px(2);
        ui::label(dc, weatherWords(n.code), words, font(Font::Strong), palette.text);
        RECT more = words; more.top = words.bottom; more.bottom = r.bottom - px(10);
        std::wstring details = L"Feels like " + temperatureText(n.feels, f) + (n.humidity >= 0 ? L", humidity " + std::to_wstring(n.humidity) + L"%" : L"") + L", wind " + windText(n.wind, f);
        ui::label(dc, details, more, font(Font::Small), palette.muted);
        return true;
    }
    int i = id - Day;
    if (i >= static_cast<int>(w.days.size())) return true;
    const auto& d = w.days[i];
    float size = static_cast<float>(px(20));
    ui::icon(dc, weatherIcon(d.code, true), static_cast<float>(r.left + px(14)), static_cast<float>((r.top + r.bottom) / 2) - size / 2, size, palette.accent);
    RECT name = r; name.left += px(46); name.right = name.left + px(100);
    ui::label(dc, dayName(d.date, view_.today), name, font(Font::Strong), palette.text);
    RECT words = r; words.left = name.right; words.right -= px(130);
    ui::label(dc, weatherWords(d.code) + (d.rain > 0 ? L", rain " + std::to_wstring(d.rain) + L"%" : L""), words, font(Font::Small), palette.muted);
    RECT range = r; range.left = r.right - px(124); range.right -= px(14);
    ui::label(dc, temperatureText(d.high, f) + L" / " + temperatureText(d.low, f), range, font(Font::Normal), palette.text, DT_RIGHT);
    return true;
}
void WeatherWindow::command(int id, int code) {
    if (code != BN_CLICKED) return;
    if (id == On) options_.on = checked(on_);
    else if (id == Fahrenheit) options_.fahrenheit = checked(fahrenheit_);
    else if (id == InNotch) options_.inNotch = checked(inNotch_);
    else if (id != Refresh) return;
    changed_(id);
    update(view_);
}
}
