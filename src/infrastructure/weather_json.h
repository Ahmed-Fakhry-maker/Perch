#pragma once
#ifndef PICOJSON_USE_LOCALE
#define PICOJSON_USE_LOCALE 0
#endif
#include "../../third_party/picojson/picojson.h"
#include "../domain/weather.h"
#include "../platform/windows_util.h"

namespace dayapp {
// Open-Meteo's forecast answer. Anything missing or malformed leaves the weather not valid.
inline Weather parseWeather(const std::string& text) {
    Weather w;
    picojson::value root;
    if (!picojson::parse(root, text).empty() || !root.is<picojson::object>()) return w;
    auto number = [](const picojson::value& v, const char* name, double& out) {
        if (!v.is<picojson::object>() || !v.contains(name) || !v.get(name).is<double>()) return false;
        out = v.get(name).get<double>(); return true;
    };
    const auto& current = root.get("current");
    double code = -1, humidity = -1, day = 1;
    w.now.valid = number(current, "temperature_2m", w.now.temperature) && number(current, "weather_code", code);
    number(current, "apparent_temperature", w.now.feels = w.now.temperature);
    number(current, "wind_speed_10m", w.now.wind);
    number(current, "relative_humidity_2m", humidity);
    number(current, "is_day", day);
    w.now.code = static_cast<int>(code); w.now.humidity = static_cast<int>(humidity); w.now.day = day != 0;
    const auto& daily = root.get("daily");
    if (!daily.is<picojson::object>() || !daily.contains("time") || !daily.get("time").is<picojson::array>()) return w;
    auto at = [&](const char* name, std::size_t i, double fallback) {
        if (!daily.contains(name) || !daily.get(name).is<picojson::array>()) return fallback;
        const auto& list = daily.get(name).get<picojson::array>();
        return i < list.size() && list[i].is<double>() ? list[i].get<double>() : fallback;
    };
    const auto& times = daily.get("time").get<picojson::array>();
    for (std::size_t i = 0; i < times.size() && i < 7; ++i) {
        if (!times[i].is<std::string>()) continue;
        WeatherDay d; d.date = fromUtf8(times[i].get<std::string>());
        d.code = static_cast<int>(at("weather_code", i, -1)); d.high = at("temperature_2m_max", i, 0); d.low = at("temperature_2m_min", i, 0);
        d.rain = static_cast<int>(at("precipitation_probability_max", i, -1));
        w.days.push_back(d);
    }
    return w;
}
}
