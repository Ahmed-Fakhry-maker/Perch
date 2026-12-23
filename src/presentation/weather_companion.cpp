#include "companions.h"
#include "weather_window.h"
#include "theme.h"
#include "../infrastructure/weather_json.h"
#include "../platform/prayer_location.h"
#include "../platform/web_get.h"
#include "../platform/worker.h"
#include <functional>
#include <mutex>

namespace dayapp {
namespace {
enum Feature { OpenWeather = 1500, ToggleWeatherNotch };
constexpr UINT weatherMessage = WM_APP + 230;              // the worker has an answer
constexpr std::uint64_t every = 30 * 60000, retry = 5 * 60000;
// What tests get instead of the internet: a mild, partly cloudy day.
WebAnswer standInWeather(const std::wstring&, const std::wstring&) {
    WebAnswer a; a.status = 200;
    a.body = R"({"current":{"temperature_2m":21.4,"apparent_temperature":20.2,"relative_humidity_2m":40,"weather_code":2,"wind_speed_10m":12.0,"is_day":1},)"
             R"("daily":{"time":["2026-12-22","2026-12-23","2026-12-24"],"weather_code":[2,61,0],"temperature_2m_max":[23.0,19.5,24.1],)"
             R"("temperature_2m_min":[13.2,12.0,14.4],"precipitation_probability_max":[10,70,0]}})";
    return a;
}
std::wstring today() {
    SYSTEMTIME t{}; GetLocalTime(&t);
    wchar_t text[16]{}; swprintf_s(text, L"%04u-%02u-%02u", t.wYear, t.wMonth, t.wDay);
    return text;
}
class WeatherCompanion : public Companion {
    struct Answer { Weather weather; std::wstring error; };
    WeatherWindow::Options options_;
    WeatherWindow::View view_;
    std::function<WebAnswer(const std::wstring&, const std::wstring&)> get_;
    WeatherWindow window_;
    std::uint64_t fetchedAt_ = 0, triedAt_ = 0;
    std::mutex mutex_;
    std::unique_ptr<Answer> answer_;
    std::unique_ptr<Worker> worker_; // last, and made on first use
public:
    explicit WeatherCompanion(CompanionContext& context)
        : Companion(context), get_(context.options.network ? std::function<WebAnswer(const std::wstring&, const std::wstring&)>(
              [](const std::wstring& host, const std::wstring& path) { return webGet(host, path, 256 * 1024); }) : standInWeather),
          window_(options_, [this](int id) { changed(id); }) {}
    ~WeatherCompanion() override { worker_.reset(); }
    void start() override {
        options_.on = context_.store.flag(L"Weather", false);
        options_.fahrenheit = context_.store.flag(L"WeatherFahrenheit", false);
        options_.inNotch = context_.store.flag(L"WeatherInNotch", false);
        if (options_.on) fetch();
    }
    void save() {
        context_.store.set(L"Weather", options_.on ? 1 : 0);
        context_.store.set(L"WeatherFahrenheit", options_.fahrenheit ? 1 : 0);
        context_.store.set(L"WeatherInNotch", options_.inNotch ? 1 : 0);
    }
    void changed(int id) {
        save();
        if (id == 1501 && !options_.on) { view_.weather = Weather(); view_.error.clear(); fetchedAt_ = 0; } // nothing kept once off
        if ((id == 1501 && options_.on) || id == 1504) fetch();
        window_.update(view_);
        context_.host.extrasChanged();
    }
    void fetch() {
        if (!options_.on || view_.fetching) return;
        prayer::City city;
        try { city = prayer::loadPreference(context_.directory + L"\\prayer.ini").city; } catch (const std::exception&) {} // shown as no city
        view_.place = city.id ? city.name : L"";
        view_.today = today();
        triedAt_ = GetTickCount64();
        if (!city.id) { view_.error.clear(); window_.update(view_); return; }
        view_.fetching = true;
        if (!worker_) worker_.reset(new Worker);
        auto path = forecastPath(city.latitude, city.longitude);
        HWND target = context_.messages;
        worker_->post([this, path, target] {
            std::unique_ptr<Answer> answer(new Answer);
            WebAnswer web = get_(L"api.open-meteo.com", path);
            if (web.status == 200) {
                answer->weather = parseWeather(web.body);
                if (!answer->weather.now.valid) answer->error = L"Open-Meteo sent an answer Perch could not read.";
            } else answer->error = !web.error.empty() ? web.error : L"Open-Meteo answered with error " + number(static_cast<int>(web.status)) + L". Perch tries again later.";
            { std::lock_guard<std::mutex> lock(mutex_); answer_ = std::move(answer); }
            if (target) PostMessageW(target, weatherMessage, 0, 0);
        });
        window_.update(view_);
    }
    std::wstring state() const {
        if (!options_.on) return L"Off";
        const auto& n = view_.weather.now;
        return n.valid ? temperatureText(n.temperature, options_.fahrenheit) + L", " + weatherWords(n.code) : L"";
    }
    void features(std::vector<NotchFeature>& list) const override {
        list.push_back(feature(OpenWeather, ui::Icon::Cloud, NotchCategory::Day, L"Weather",
            L"forecast temperature rain sun cloud wind humidity today tomorrow \u0627\u0644\u0637\u0642\u0633 \u062F\u0631\u062C\u0629 \u0627\u0644\u062D\u0631\u0627\u0631\u0629 \u0645\u0637\u0631", state()).tile(5, L"Weather", true));
        list.push_back(feature(ToggleWeatherNotch, ui::Icon::NotchWeather, NotchCategory::Settings, L"Weather in the notch",
            L"temperature closed show forecast \u0627\u0644\u0637\u0642\u0633", options_.on ? onOff(options_.inNotch) : L"Weather is off"));
    }
    bool run(int id) override {
        if (id == OpenWeather) {
            if (options_.on && GetTickCount64() - fetchedAt_ > 15 * 60000) fetch();
            context_.show(window_, OpenWeather);
            return true;
        }
        if (id == ToggleWeatherNotch) {
            if (!options_.on) { context_.show(window_, OpenWeather); return true; } // turned on there, with what it sends explained
            options_.inNotch = !options_.inNotch; save();
            context_.host.extrasNotice(options_.inNotch ? L"The closed notch shows the temperature when nothing else is going on." : L"The notch no longer shows the weather.", false);
            context_.host.extrasChanged();
            return true;
        }
        return false;
    }
    void tick() override {
        if (!options_.on || view_.fetching) return;
        auto now = GetTickCount64();
        if ((fetchedAt_ && now - fetchedAt_ >= every) || (!fetchedAt_ && now - triedAt_ >= retry)) fetch();
    }
    bool message(UINT message, WPARAM, LPARAM, LRESULT& result) override {
        if (message != weatherMessage) return false;
        result = 0;
        std::unique_ptr<Answer> answer;
        { std::lock_guard<std::mutex> lock(mutex_); answer = std::move(answer_); }
        if (!answer) return true;
        view_.fetching = false;
        if (!options_.on) return true; // turned off while asking
        if (answer->error.empty()) { view_.weather = answer->weather; view_.error.clear(); fetchedAt_ = GetTickCount64(); }
        else view_.error = answer->error; // the last forecast stays
        window_.update(view_);
        context_.host.extrasChanged();
        return true;
    }
    void snapshot(NotchSnapshot& s) override {
        const auto& n = view_.weather.now;
        if (!options_.on || !options_.inNotch || !n.valid) return;
        NotchExtra e; e.id = OpenWeather; e.icon = static_cast<int>(weatherIcon(n.code, n.day)); e.level = ExtraLevel::Quiet;
        e.label = weatherWords(n.code); e.value = temperatureText(n.temperature, options_.fahrenheit); // the number is the changing part, drawn bold
        s.extras.push_back(e);
    }
    bool translate(MSG& message) override { return window_.translate(message); }
    void stop() override { worker_.reset(); }
};
}
std::unique_ptr<Companion> makeWeatherCompanion(CompanionContext& context) { return std::unique_ptr<Companion>(new WeatherCompanion(context)); }
}
