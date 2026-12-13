#pragma once
#include "task_repository.h"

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
        validateSchedule(dueAt, reminderMinutes);
        Task task = repository_.insert(validatedTitle(title), dueAt, reminderMinutes);
        previous_ = task;
        undo_ = Undo::RemoveAdded;
        return task;
    }
    void rename(TaskId id, const std::wstring& title) {
        Task task = repository_.get(id);
        edit(id, title, task.dueAt, task.reminderMinutes);
    }
    void edit(TaskId id, const std::wstring& title, std::int64_t dueAt, int reminderMinutes) {
        validateSchedule(dueAt, reminderMinutes);
        Task before = repository_.get(id), after = before;
        after.title = validatedTitle(title);
        after.dueAt = dueAt;
        after.reminderMinutes = reminderMinutes;
        repository_.update(after);
        previous_ = before;
        undo_ = Undo::RestoreChanged;
    }
    void toggleCompleted(TaskId id) {
        Task before = repository_.get(id), after = before;
        after.completed = !after.completed;
        repository_.update(after);
        previous_ = before;
        undo_ = Undo::RestoreChanged;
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
