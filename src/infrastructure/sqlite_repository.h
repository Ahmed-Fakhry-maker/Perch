#pragma once
#include "../platform/windows_util.h"
#include "../application/task_repository.h"
#include "../application/calendar_sync.h"
#include "../application/focus_timer.h"
#include <memory>

namespace dayapp {
// SQLite's stable C ABI is resolved from the Windows system component. No DLL
// is searched for in the working directory or downloaded at application startup.
class SqliteRepository final : public TaskRepository, public CalendarSyncRepository, public FocusStatistics {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    // With dailyCopies, a dated copy is kept in the backups folder beside the database for seven days of use.
    explicit SqliteRepository(const std::wstring& databasePath, bool dailyCopies = false);
    static void dailyBackup(const std::wstring& path, const std::wstring& folder, const std::wstring& today = L"");
    // Recovery, used before the database is opened.
    static bool damaged(const std::wstring& path);
    static std::wstring newestBackup(const std::wstring& folder);
    // Puts the backup in place and returns where the damaged file was kept.
    static std::wstring restoreBackup(const std::wstring& path, const std::wstring& backup);
    ~SqliteRepository();
    SqliteRepository(const SqliteRepository&) = delete;
    SqliteRepository& operator=(const SqliteRepository&) = delete;
    Task insert(const NewTask& task) override;
    Task insert(const std::wstring& title, std::int64_t dueAt = 0, int reminderMinutes = -1) { return insert(NewTask{title, dueAt, reminderMinutes}); }
    Task get(TaskId id) override;
    void update(const Task& task) override;
    void remove(TaskId id) override;
    void restore(const Task& task) override;
    int count(const Query& query) override;
    Counts counts(std::int64_t dayEnd = 0) override;
    std::vector<Task> page(const Query& query, int offset, int limit) override;
    std::int64_t nextReminderAt() override;
    std::vector<Task> dueReminders(std::int64_t now, int limit) override;
    void markReminderDelivered(const Task& task, std::int64_t now) override;
    void snooze(const Task& task, std::int64_t until) override;
    Task nextDue(std::int64_t now) override;
    TaskId findDuplicate(const std::wstring& title, std::int64_t dueAt) override;
    int position(const Task& task) override;
    FocusDay focusDay(const std::wstring& day) override;
    void creditFocus(const std::wstring& day, int minutes) override;
    // Consistent copy of the open database. The destination is replaced.
    void backup(const std::wstring& destination);
    // Adds tasks from a Perch or Tandone database, skipping ones already here. Returns the number added.
    int importTasks(const std::wstring& source);
    // UTF-8 CSV that opens safely in a spreadsheet.
    std::string exportCsv();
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
