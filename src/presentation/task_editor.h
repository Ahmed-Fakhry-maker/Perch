#pragma once
#include "../domain/task.h"
#include "../platform/windows_util.h"
#include <functional>
#include <memory>

namespace dayapp {
// What the editor shows and returns. A zero id is a task that has not been saved yet.
struct TaskDraft {
    TaskId id=0;
    std::wstring title;
    std::int64_t dueAt=0;
    int reminderMinutes=-1,repeat=RepeatNone;
    bool starred=false,completed=false;
    std::wstring detail; // a quiet line, such as the Google Calendar state
};
enum class EditorAction { Save, Delete, Complete, Focus, Calendar };

// Every detail of one task, as a panel inside the notch.
class TaskEditor {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    explicit TaskEditor(std::function<void(EditorAction)> act);
    ~TaskEditor();
    HWND show(HWND parent,const TaskDraft& draft); // fills the fields; returns the one that should have the keyboard
    HWND resume();                                 // the same, with the fields as they were left
    HWND handle() const;
    TaskDraft draft() const;                       // throws a clear message when something is missing
    void setWhen(const SYSTEMTIME& local);
    SYSTEMTIME when() const;                       // the chosen time, or the next full hour
    TaskId task() const;                           // the saved task being edited, or zero
    bool unsaved() const;
    void settle();                                 // after saving or leaving: nothing is unsaved
    void clear();                                  // the task is gone; keep the text as a new task
    void fail(const std::wstring& message);
    bool translate(MSG& message);
};
}
