#pragma once
#include "../domain/task.h"

namespace dayapp {
class TaskRepository {
public:
    virtual ~TaskRepository() = default;
    virtual Task insert(const std::wstring& title, std::int64_t dueAt = 0, int reminderMinutes = -1) = 0;
    virtual Task get(TaskId id) = 0;
    virtual void update(const Task& task) = 0;
    virtual void remove(TaskId id) = 0;
    virtual void restore(const Task& task) = 0;
    virtual int count(const Query& query) = 0;
    virtual Counts counts() = 0;
    virtual std::vector<Task> page(const Query& query, int offset, int limit) = 0;
    virtual std::int64_t nextReminderAt() = 0;
    virtual std::vector<Task> dueReminders(std::int64_t now, int limit) = 0;
    virtual void markReminderDelivered(const Task& task, std::int64_t now) = 0;
};
}
