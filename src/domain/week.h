#pragma once
#include "civil_calendar.h"

namespace dayapp { namespace civil {
struct IsoWeek { int year, week; };
// ISO 8601 weeks start on Monday. Week 1 is the one with the year's first Thursday, so the first
// days of January can belong to the last week of the year before, and the last days of December
// to week 1 of the next.
inline IsoWeek isoWeek(int day) {
    int thursday = day - (weekday(day) + 6) % 7 + 3;
    int year = gregorianDate(thursday).year;
    return {year, (thursday - gregorianDay({year, 1, 1})) / 7 + 1};
}
inline int dayOfYear(int day) { return day - gregorianDay({gregorianDate(day).year, 1, 1}) + 1; }
inline int daysInYear(int year) { return gregorianLeap(year) ? 366 : 365; }
} }
