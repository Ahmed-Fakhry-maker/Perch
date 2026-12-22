// Weather from a saved Open-Meteo answer, and the words and numbers shown. No network.
#include "../src/infrastructure/weather_json.h"
#include "../src/platform/web_get.h"
#include <iostream>

using namespace dayapp;
namespace {
int checks = 0;
void expect(bool ok, const char* message) { ++checks; if (!ok) throw std::runtime_error(message); }
const char* sample = R"({"latitude":30.0,"current":{"time":"2026-12-22T21:00","temperature_2m":16.3,"apparent_temperature":14.9,"relative_humidity_2m":63,)"
    R"("weather_code":0,"wind_speed_10m":9.4,"is_day":0},"daily":{"time":["2026-12-22","2026-12-23","2026-12-24"],"weather_code":[3,2,61],)"
    R"("temperature_2m_max":[21.0,22.4,19.1],"temperature_2m_min":[12.1,12.9,13.0],"precipitation_probability_max":[0,5,60]}})";
}
int main() {
    try {
        auto w = parseWeather(sample);
        expect(w.now.valid && w.now.code == 0 && !w.now.day && w.now.humidity == 63, "Current weather");
        expect(w.now.temperature > 16.2 && w.now.feels < 15 && w.now.wind > 9, "with its numbers");
        expect(w.days.size() == 3 && w.days[2].code == 61 && w.days[2].rain == 60 && w.days[1].high > 22.3 && w.days[0].low < 12.2, "Three days");
        expect(!parseWeather("").now.valid && !parseWeather("{\"current\":{}}").now.valid && !parseWeather("[1,2]").now.valid, "Nothing usable, nothing shown");
        expect(parseWeather(R"({"current":{"temperature_2m":5,"weather_code":3}})").days.empty(), "Days are optional");
        expect(weatherWords(0) == L"Clear" && weatherWords(63) == L"Rain" && weatherWords(96) == L"Thunderstorm with hail" && weatherWords(7) == L"Unknown", "Words");
        expect(rainy(61) && rainy(81) && rainy(95) && !rainy(3) && !rainy(71), "Rain");
        expect(temperatureText(21.4, false) == L"21\u00B0" && temperatureText(21.4, true) == L"71\u00B0", "Celsius and Fahrenheit");
        expect(temperatureText(-0.4, false) == L"0\u00B0" && temperatureText(-5.6, false) == L"-6\u00B0", "Never minus zero");
        expect(windText(16.1, false) == L"16 km/h" && windText(16.1, true) == L"10 mph", "Wind");
        expect(forecastPath(30.0444, 31.2357).find(L"latitude=30.0444&longitude=31.2357") != std::wstring::npos, "The place, with a decimal point");
        expect(forecastPath(-33.9, 18.4).find(L"latitude=-33.9000&longitude=18.4000") != std::wstring::npos, "South and east");
        expect(coordinate(-0.5) == L"-0.5000" && coordinate(0) == L"0.0000" && coordinate(51.47799) == L"51.4780", "Near zero, and rounded");
        expect(dayName(L"2026-12-22", L"2026-12-22") == L"Today" && dayName(L"2026-12-23", L"2026-12-22") == L"Tomorrow", "Today and tomorrow");
        expect(dayName(L"2026-12-24", L"2026-12-22") == L"Thursday" && dayName(L"2027-01-01", L"2026-12-22") == L"Friday", "Weekdays");
        expect(dayName(L"2024-02-29", L"") == L"Thursday" && dayName(L"bad", L"") == L"bad", "Leap days, and dates it cannot read");
        expect(urlEncode(L"Fairuz & Co") == L"Fairuz%20%26%20Co" && urlEncode(L"\u0641") == L"%D9%81", "Query values");
        std::cout << "PASS: " << checks << " weather checks (a saved Open-Meteo answer; no network).\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL after " << checks << ": " << error.what() << "\n";
        return 1;
    }
}
