#pragma once
#include "../platform/windows_util.h"
#include "../application/task_repository.h"
#include "../application/calendar_sync.h"
#include <memory>

namespace dayapp {
// SQLite's stable C ABI is resolved from the Windows system component. No DLL
// is searched for in the working directory or downloaded at application startup.
class SqliteRepository final : public TaskRepository, public CalendarSyncRepository {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    explicit SqliteRepository(const std::wstring& databasePath);
    ~SqliteRepository();
    SqliteRepository(const SqliteRepository&) = delete;
    SqliteRepository& operator=(const SqliteRepository&) = delete;
    Task insert(const std::wstring& title, std::int64_t dueAt = 0, int reminderMinutes = -1) override;
    Task get(TaskId id) override;
    void update(const Task& task) override;
    void remove(TaskId id) override;
    void restore(const Task& task) override;
    int count(const Query& query) override;
    Counts counts() override;
    std::vector<Task> page(const Query& query, int offset, int limit) override;
    std::int64_t nextReminderAt() override;
    std::vector<Task> dueReminders(std::int64_t now, int limit) override;
    void markReminderDelivered(const Task& task, std::int64_t now) override;
    CalendarConfig calendarConfig() override;
    void setCalendarClient(const std::wstring& id, const std::wstring& secret) override;
    CalendarConnection calendarConnection() override;
    void connectCalendar(const CalendarConnection& connection) override;
    void enableCalendar(bool enabled) override;
    bool seedCalendar(int limit = 64) override;
    bool nextCalendarWork(std::int64_t now, CalendarWork& work) override;
    void finishCalendarWork(const CalendarWork& work, const CalendarResult& result, std::int64_t now) override;
    std::int64_t nextCalendarAttempt() override;
    void retryCalendar() override;
    std::wstring calendarTaskStatus(TaskId id) override;
    int calendarPendingCount() override;
    int calendarEligibleCount(std::int64_t now) override;
    std::wstring calendarAttentionSummary() override;
};
}
