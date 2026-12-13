#pragma once
#include "windows_util.h"
#include <cstdint>
#include <iomanip>
#include <sstream>

namespace dayapp {
inline std::int64_t currentTime() {
    FILETIME value{}; GetSystemTimeAsFileTime(&value);
    ULARGE_INTEGER ticks{}; ticks.LowPart=value.dwLowDateTime; ticks.HighPart=value.dwHighDateTime;
    return static_cast<std::int64_t>(ticks.QuadPart / 10000000ULL) - 11644473600LL;
}
inline SYSTEMTIME localTaskTime(std::int64_t seconds) {
    ULARGE_INTEGER ticks{}; ticks.QuadPart=(static_cast<unsigned long long>(seconds)+11644473600ULL)*10000000ULL;
    FILETIME value{ticks.LowPart,ticks.HighPart}; SYSTEMTIME utc{}, local{};
    if (!FileTimeToSystemTime(&value,&utc) || !SystemTimeToTzSpecificLocalTime(nullptr,&utc,&local))
        throw std::invalid_argument("This task time cannot be displayed. Choose another date.");
    return local;
}
inline std::int64_t taskTimeFromLocal(SYSTEMTIME local) {
    local.wMilliseconds=0;
    SYSTEMTIME utc{}, roundTrip{}; FILETIME value{};
    if (!TzSpecificLocalTimeToSystemTime(nullptr,&local,&utc) || !SystemTimeToFileTime(&utc,&value) ||
        !SystemTimeToTzSpecificLocalTime(nullptr,&utc,&roundTrip) ||
        roundTrip.wYear!=local.wYear || roundTrip.wMonth!=local.wMonth || roundTrip.wDay!=local.wDay ||
        roundTrip.wHour!=local.wHour || roundTrip.wMinute!=local.wMinute || roundTrip.wSecond!=local.wSecond)
        throw std::invalid_argument("This local time is unavailable because the clocks change. Choose another time.");
    ULARGE_INTEGER ticks{}; ticks.LowPart=value.dwLowDateTime; ticks.HighPart=value.dwHighDateTime;
    return static_cast<std::int64_t>(ticks.QuadPart/10000000ULL)-11644473600LL;
}
inline std::wstring formattedLocalTime(const SYSTEMTIME& local) {
    std::wostringstream text;
    text<<std::setfill(L'0')<<std::setw(4)<<local.wYear<<L'-'<<std::setw(2)<<local.wMonth<<L'-'<<std::setw(2)<<local.wDay
        <<L"  "<<std::setw(2)<<local.wHour<<L':'<<std::setw(2)<<local.wMinute<<L':'<<std::setw(2)<<local.wSecond;
    return text.str();
}
inline std::wstring formattedTaskTime(std::int64_t seconds) {return formattedLocalTime(localTaskTime(seconds));}
inline int utcOffsetMinutes(const SYSTEMTIME& local,std::int64_t utcSeconds) {
    FILETIME value{};if(!SystemTimeToFileTime(&local,&value))throw std::invalid_argument("Could not read the local time zone.");
    ULARGE_INTEGER ticks{};ticks.LowPart=value.dwLowDateTime;ticks.HighPart=value.dwHighDateTime;
    return static_cast<int>((static_cast<std::int64_t>(ticks.QuadPart/10000000ULL)-11644473600LL-utcSeconds)/60);
}
inline std::wstring utcOffsetText(int minutes) {
    std::wostringstream out;int absolute=minutes<0?-minutes:minutes;
    out<<L"UTC"<<(minutes<0?L'-':L'+')<<std::setfill(L'0')<<std::setw(2)<<absolute/60<<L':'<<std::setw(2)<<absolute%60;
    return out.str();
}
}
