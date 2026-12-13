#pragma once
#include <cstdint>
#include <cwctype>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace dayapp {
using TaskId = std::int64_t;
struct Task {
    TaskId id = 0;
    std::wstring title;
    bool completed = false;
    bool starred = false;
    std::int64_t createdAt = 0;
    std::int64_t updatedAt = 0;
    std::int64_t dueAt = 0; // UTC Unix seconds; zero means no task time.
    int reminderMinutes = -1; // -1 disables reminders; zero means at task time.
    std::int64_t reminderDeliveredAt = 0;
    std::int64_t snoozeUntil = 0; // UTC; postpones an already shown reminder.
    int repeat = 0;               // A Repeat value. Completing moves the task to its next time.
};
enum Repeat { RepeatNone, RepeatDaily, RepeatWeekdays, RepeatWeekly, RepeatMonthly, RepeatCount };
struct NewTask {
    std::wstring title;
    std::int64_t dueAt;
    int reminderMinutes;
    bool starred;
    int repeat;
    NewTask(std::wstring t = {}, std::int64_t due = 0, int reminder = -1, bool star = false, int rule = RepeatNone)
        : title(std::move(t)), dueAt(due), reminderMinutes(reminder), starred(star), repeat(rule) {}
};
// Today includes overdue tasks. Query::dayEnd is the next local midnight.
enum class Filter { All, Today, Upcoming, Important, Completed };
struct Query {
    Filter filter = Filter::All;
    std::wstring search;
    std::int64_t dayEnd = 0;
};
struct Counts {
    int all = 0;
    int active = 0;
    int important = 0;
    int completed = 0;
    int today = 0;
    int upcoming = 0;
};
inline void validateSchedule(std::int64_t dueAt, int reminderMinutes) {
    if (dueAt < 0 || dueAt > 32503679999LL)
        throw std::invalid_argument("Choose a task date before the year 3000.");
    if (reminderMinutes != -1 && reminderMinutes != 0 && reminderMinutes != 5 &&
        reminderMinutes != 15 && reminderMinutes != 30 && reminderMinutes != 60 && reminderMinutes != 1440)
        throw std::invalid_argument("Choose a reminder from the list.");
    if (!dueAt && reminderMinutes != -1)
        throw std::invalid_argument("Set a task date and time before adding a reminder.");
}
inline void validateRepeat(std::int64_t dueAt, int repeat) {
    if (repeat < RepeatNone || repeat >= RepeatCount) throw std::invalid_argument("Choose a repeat option from the list.");
    if (!dueAt && repeat) throw std::invalid_argument("Set a task date and time before repeating it.");
}
inline std::wstring validatedTitle(const std::wstring& input) {
    auto whitespace = [](wchar_t c) {
        return std::iswspace(c) || c == 0x00A0 || (c >= 0x2000 && c <= 0x200A) || c == 0x3000;
    };
    std::size_t first = 0, last = input.size();
    while (first < last && whitespace(input[first])) ++first;
    while (last > first && whitespace(input[last - 1])) --last;
    if (first == last) throw std::invalid_argument("Give your task a name first.");
    std::wstring title = input.substr(first, last - first);
    if (title.size() > 240) throw std::invalid_argument("Keep the task name to 240 characters or fewer.");
    for (wchar_t c : title)
        if (c < 32 || c == 127) throw std::invalid_argument("Use a single line for your task name.");
    return title;
}
}
