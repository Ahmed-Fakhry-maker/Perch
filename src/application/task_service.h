#pragma once
#include "task_repository.h"
#include "../platform/task_time.h"

namespace dayapp {
// Only one previous task is retained. Undo cannot grow with usage or dataset size.
class TaskService {
    enum class Undo { None, RemoveAdded, RestoreDeleted, RestoreChanged };
    TaskRepository& repository_;
    Undo undo_ = Undo::None;
    Task previous_;
public:
    explicit TaskService(TaskRepository& repository) : repository_(repository) {}
    Task add(const std::wstring& title, std::int64_t dueAt = 0, int reminderMinutes = -1) {
        return add(NewTask{title, dueAt, reminderMinutes});
    }
    // Title, schedule and importance are one insert, so one Undo removes them all.
    Task add(const NewTask& value) {
        validateSchedule(value.dueAt, value.reminderMinutes);
        validateRepeat(value.dueAt, value.repeat);
        NewTask clean = value;
        clean.title = validatedTitle(value.title);
        Task task = repository_.insert(clean);
        previous_ = task;
        undo_ = Undo::RemoveAdded;
        return task;
    }
    void rename(TaskId id, const std::wstring& title) {
        Task task = repository_.get(id);
        edit(id, title, task.dueAt, task.reminderMinutes, task.repeat);
    }
    void edit(TaskId id, const std::wstring& title, std::int64_t dueAt, int reminderMinutes, int repeat = RepeatNone) {
        edit(id, NewTask(title, dueAt, reminderMinutes, repository_.get(id).starred, repeat));
    }
    // Every field is one change, so one Undo restores them all.
    void edit(TaskId id, const NewTask& value) {
        validateSchedule(value.dueAt, value.reminderMinutes);
        validateRepeat(value.dueAt, value.repeat);
        Task before = repository_.get(id), after = before;
        after.title = validatedTitle(value.title);
        after.dueAt = value.dueAt;
        after.reminderMinutes = value.reminderMinutes;
        after.repeat = value.repeat;
        after.starred = value.starred;
        after.reminderDeliveredAt = after.snoozeUntil = 0; // Used only when the schedule changed.
        repository_.update(after);
        previous_ = before;
        undo_ = Undo::RestoreChanged;
    }
    // Returns the next time when a repeating task moved on instead of finishing.
    std::int64_t toggleCompleted(TaskId id, std::int64_t now = currentTime()) {
        Task before = repository_.get(id), after = before;
        bool advance = !before.completed && before.repeat && before.dueAt;
        if (advance) {
            after.dueAt = nextRepeat(before.dueAt, before.repeat, now);
            after.reminderDeliveredAt = after.snoozeUntil = 0;
        } else after.completed = !after.completed;
        repository_.update(after);
        previous_ = before;
        undo_ = Undo::RestoreChanged;
        return advance ? after.dueAt : 0;
    }
    void toggleStarred(TaskId id) {
        Task before = repository_.get(id), after = before;
        after.starred = !after.starred;
        repository_.update(after);
        previous_ = before;
        undo_ = Undo::RestoreChanged;
    }
    void remove(TaskId id) {
        Task task = repository_.get(id);
        repository_.remove(id);
        previous_ = task;
        undo_ = Undo::RestoreDeleted;
    }
    bool canUndo() const { return undo_ != Undo::None; }
    void undo() {
        switch (undo_) {
        case Undo::RemoveAdded: repository_.remove(previous_.id); break;
        case Undo::RestoreDeleted: repository_.restore(previous_); break;
        case Undo::RestoreChanged: repository_.update(previous_); break;
        case Undo::None: return;
        }
        undo_ = Undo::None;
        previous_ = Task{};
    }
};
}
