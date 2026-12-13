#pragma once
#include <cstdint>
#include <cwctype>
#include <stdexcept>
#include <string>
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
};
enum class Filter { All, Important, Completed };
struct Query {
    Filter filter = Filter::All;
    std::wstring search;
};
struct Counts {
    int all = 0;
    int active = 0;
    int important = 0;
    int completed = 0;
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
