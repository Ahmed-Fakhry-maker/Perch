#pragma once
#include "windows_util.h"
#include "../domain/civil_calendar.h"
#include "../domain/task.h"
#include <algorithm>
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
inline civil::Date civilDate(const SYSTEMTIME& local) {return {local.wYear,local.wMonth,local.wDay};}
// Repeats keep the local clock time. Months without the day use their last day.
inline std::int64_t nextRepeat(std::int64_t due,int repeat,std::int64_t now) {
    SYSTEMTIME start=localTaskTime(due);
    int first=civil::gregorianDay(civilDate(start));
    // Jump close to now so a long neglected task does not walk through every day.
    int skip=now>due?static_cast<int>((now-due)/86400):0;
    int from=repeat==RepeatMonthly?skip/31:repeat==RepeatWeekly?skip/7:skip;
    for(int step=std::max(1,from-1);;++step) {
        civil::Date date;
        if(repeat==RepeatMonthly) {
            int month=start.wYear*12+start.wMonth-1+step;
            date={month/12,month%12+1,start.wDay};
            date.day=std::min(date.day,civil::monthDays(date.year,date.month));
        } else {
            int day=first+step*(repeat==RepeatWeekly?7:1),weekday=civil::weekday(day);
            if(repeat==RepeatWeekdays&&(weekday==0||weekday==6))continue;
            date=civil::gregorianDate(day);
        }
        if(date.year>2999)throw std::invalid_argument("This task has no later repeat. Choose another date.");
        SYSTEMTIME local=start;
        local.wYear=static_cast<WORD>(date.year);local.wMonth=static_cast<WORD>(date.month);local.wDay=static_cast<WORD>(date.day);
        std::int64_t next=0;
        try {next=taskTimeFromLocal(local);}
        catch(const std::invalid_argument&) {
            // Skipped by a daylight-saving change: use the same minute an hour later.
            if(++local.wHour>23)continue;
            next=taskTimeFromLocal(local);
        }
        if(next>now&&next>due)return next;
    }
}
// The next local midnight, as UTC seconds. Midnight itself may be skipped by daylight saving.
inline std::int64_t localDayEnd(std::int64_t now) {
    auto date=civil::gregorianDate(civil::gregorianDay(civilDate(localTaskTime(now)))+1);
    SYSTEMTIME next{};next.wYear=static_cast<WORD>(date.year);next.wMonth=static_cast<WORD>(date.month);next.wDay=static_cast<WORD>(date.day);
    try {return taskTimeFromLocal(next);}
    catch(const std::invalid_argument&) {next.wHour=1;return taskTimeFromLocal(next);}
}
// "Today, 14:30", "Tomorrow, 09:00" or "Tue 15 Dec, 14:30". The year appears only when it differs.
inline std::wstring friendlyTaskTime(std::int64_t due,std::int64_t now) {
    static const wchar_t* days[]={L"Sun",L"Mon",L"Tue",L"Wed",L"Thu",L"Fri",L"Sat"};
    SYSTEMTIME local=localTaskTime(due),today=localTaskTime(now);
    int day=civil::gregorianDay(civilDate(local)),current=civil::gregorianDay(civilDate(today));
    std::wostringstream text;
    if(day==current)text<<L"Today";
    else if(day==current+1)text<<L"Tomorrow";
    else if(day==current-1)text<<L"Yesterday";
    else {
        text<<days[civil::weekday(day)]<<L' '<<civil::number(local.wDay)<<L' '<<std::wstring(civil::monthName(local.wMonth)).substr(0,3);
        if(local.wYear!=today.wYear)text<<L' '<<civil::number(local.wYear);
    }
    text<<L", "<<std::setfill(L'0')<<std::setw(2)<<local.wHour<<L':'<<std::setw(2)<<local.wMinute;
    if(local.wSecond)text<<L':'<<std::setw(2)<<local.wSecond;
    return text.str();
}
inline const wchar_t* repeatName(int repeat) {
    static const wchar_t* names[]={L"Does not repeat",L"Every day",L"Every weekday",L"Every week",L"Every month"};
    return names[repeat>=0&&repeat<RepeatCount?repeat:0];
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
