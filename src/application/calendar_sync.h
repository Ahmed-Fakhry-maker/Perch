#pragma once
#include "../domain/task.h"
#include <string>

namespace dayapp {
struct CalendarConfig {
    std::wstring databaseId, clientId, clientSecret, activeSubject;
};
struct CalendarConnection {
    std::wstring subject, email, calendarId;
    bool enabled = false;
    bool blocked = false;
    bool seedComplete = false;
    TaskId seedCursor = 0;
    std::wstring error;
};
struct CalendarWork {
    std::wstring subject, databaseId, calendarId, eventId, etag;
    Task task;
    bool taskExists = false, remoteKnown = false;
    std::int64_t revision = 0;
    int attempts = 0;
};
enum class CalendarAction { Publish, Remove, Skip };
inline CalendarAction calendarAction(const CalendarWork& work, std::int64_t now) {
    bool eligible = work.taskExists && !work.task.completed && work.task.dueAt > 0 &&
        work.task.reminderMinutes >= 0 && (work.remoteKnown || work.task.dueAt - work.task.reminderMinutes * 60LL > now);
    return eligible ? CalendarAction::Publish : work.eventId.empty() ? CalendarAction::Skip : CalendarAction::Remove;
}
inline std::wstring calendarSkipReason(const CalendarWork& work, std::int64_t now) {
    if (work.taskExists && !work.task.completed && work.task.dueAt > 0 && work.task.reminderMinutes >= 0 &&
        work.task.dueAt - work.task.reminderMinutes * 60LL <= now) return L"Reminder already passed";
    return L"Not published";
}
// Retry state is durable; jitter is supplied by the caller, making this testable.
inline int calendarRetrySeconds(int attempts, unsigned jitter) {
    int shift = attempts < 0 ? 0 : attempts > 9 ? 9 : attempts;
    return (5 << shift) + static_cast<int>(jitter % 5);
}
struct CalendarResult {
    enum class Kind { Published, Removed, Retry, Attention, Reconnect, Missing };
    Kind kind = Kind::Retry;
    std::wstring etag, message;
    int retryAfter = 0;
};
class CalendarSyncRepository {
public:
    virtual ~CalendarSyncRepository() = default;
    virtual CalendarConfig calendarConfig() = 0;
    virtual void setCalendarClient(const std::wstring& id, const std::wstring& secret) = 0;
    virtual CalendarConnection calendarConnection() = 0;
    virtual void connectCalendar(const CalendarConnection& connection) = 0;
    virtual void enableCalendar(bool enabled) = 0;
    virtual bool seedCalendar(int limit = 64) = 0;
    virtual bool nextCalendarWork(std::int64_t now, CalendarWork& work) = 0;
    virtual void finishCalendarWork(const CalendarWork& work, const CalendarResult& result, std::int64_t now) = 0;
    virtual std::int64_t nextCalendarAttempt() = 0;
    virtual void retryCalendar() = 0;
    virtual std::wstring calendarTaskStatus(TaskId id) = 0;
    virtual int calendarPendingCount() = 0;
    virtual int calendarEligibleCount(std::int64_t now) = 0;
    virtual std::wstring calendarAttentionSummary() = 0;
};
}
