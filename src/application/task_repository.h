#pragma once
#include "../domain/task.h"

namespace dayapp {
class TaskRepository {
public:
    virtual ~TaskRepository() = default;
    virtual Task insert(const NewTask& task) = 0;
    virtual Task get(TaskId id) = 0;
    virtual void update(const Task& task) = 0;
    virtual void remove(TaskId id) = 0;
    virtual void restore(const Task& task) = 0;
    virtual int count(const Query& query) = 0;
    virtual Counts counts(std::int64_t dayEnd = 0) = 0;
    virtual std::vector<Task> page(const Query& query, int offset, int limit) = 0;
    virtual std::int64_t nextReminderAt() = 0;
    virtual std::vector<Task> dueReminders(std::int64_t now, int limit) = 0;
    virtual void markReminderDelivered(const Task& task, std::int64_t now) = 0;
    virtual void snooze(const Task& task, std::int64_t until) = 0;
    // Nearest unfinished scheduled task after now, with or without a reminder. ID zero means none.
    virtual Task nextDue(std::int64_t now) = 0;
    virtual TaskId findDuplicate(const std::wstring& title, std::int64_t dueAt) = 0;
    // Zero-based row of an existing task in the All tasks list.
    virtual int position(const Task& task) = 0;
};
}
