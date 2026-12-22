#pragma once
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <string>
#include <vector>

namespace dayapp {
struct WeatherNow { bool valid = false, day = true; double temperature = 0, feels = 0, wind = 0; int humidity = -1, code = -1; };
struct WeatherDay { std::wstring date; int code = -1, rain = -1; double high = 0, low = 0; };
struct Weather { WeatherNow now; std::vector<WeatherDay> days; };
// The words for a WMO weather code, as Open-Meteo sends.
inline std::wstring weatherWords(int code) {
    switch (code) {
    case 0: return L"Clear"; case 1: return L"Mostly clear"; case 2: return L"Partly cloudy"; case 3: return L"Cloudy";
    case 45: case 48: return L"Fog";
    case 51: case 53: case 55: return L"Drizzle"; case 56: case 57: return L"Freezing drizzle";
    case 61: return L"Light rain"; case 63: return L"Rain"; case 65: return L"Heavy rain"; case 66: case 67: return L"Freezing rain";
    case 71: return L"Light snow"; case 73: return L"Snow"; case 75: return L"Heavy snow"; case 77: return L"Snow grains";
    case 80: return L"Light showers"; case 81: return L"Showers"; case 82: return L"Heavy showers"; case 85: case 86: return L"Snow showers";
    case 95: return L"Thunderstorm"; case 96: case 99: return L"Thunderstorm with hail";
    }
    return L"Unknown";
}
inline bool rainy(int code) { return (code >= 51 && code <= 67) || (code >= 80 && code <= 82) || code >= 95; }
// "21°", from Celsius, in Fahrenheit when asked. Never "-0°".
inline std::wstring temperatureText(double celsius, bool fahrenheit) {
    long value = std::lround(fahrenheit ? celsius * 9 / 5 + 32 : celsius);
    return std::to_wstring(value == 0 ? 0L : value) + L"\u00B0";
}
inline std::wstring windText(double kmh, bool miles) {
    return std::to_wstring(std::lround(miles ? kmh / 1.609344 : kmh)) + (miles ? L" mph" : L" km/h");
}
// Degrees with four decimals and "." as the point, whatever the C locale says.
inline std::wstring coordinate(double degrees) {
    long scaled = std::lround(degrees * 10000);
    wchar_t text[32]{};
    std::swprintf(text, 32, L"%ls%ld.%04ld", scaled < 0 ? L"-" : L"", std::labs(scaled) / 10000, std::labs(scaled) % 10000);
    return text;
}
// The forecast request for a place.
inline std::wstring forecastPath(double latitude, double longitude) {
    return L"/v1/forecast?latitude=" + coordinate(latitude) + L"&longitude=" + coordinate(longitude) +
        L"&current=temperature_2m,apparent_temperature,relative_humidity_2m,weather_code,wind_speed_10m,is_day"
        L"&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max&timezone=auto&forecast_days=3";
}
// "Today", "Tomorrow" or the weekday of a date such as "2026-12-24", given today's.
inline std::wstring dayName(const std::wstring& date, const std::wstring& today) {
    static const wchar_t* names[] = {L"Sunday", L"Monday", L"Tuesday", L"Wednesday", L"Thursday", L"Friday", L"Saturday"};
    int y = 0, m = 0, d = 0, ty = 0, tm = 0, td = 0;
    if (std::swscanf(date.c_str(), L"%d-%d-%d", &y, &m, &d) != 3 || m < 1 || m > 12) return date;
    auto serial = [](int year, int month, int day) { // days since 1970-01-01, proleptic Gregorian
        year -= month <= 2; int era = (year >= 0 ? year : year - 399) / 400, yoe = year - era * 400;
        int doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
        return era * 146097 + doe - 719468;
    };
    int days = serial(y, m, d);
    if (std::swscanf(today.c_str(), L"%d-%d-%d", &ty, &tm, &td) == 3) {
        int now = serial(ty, tm, td);
        if (days == now) return L"Today";
        if (days == now + 1) return L"Tomorrow";
    }
    return names[((days % 7) + 11) % 7]; // 1970-01-01 was a Thursday
}
}
