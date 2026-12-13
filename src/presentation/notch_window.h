#pragma once
#include "../application/notch_presenter.h"
#include "../application/notch_features.h"
#include "../platform/windows_util.h"
#include <memory>
#include <vector>

namespace dayapp {
// Everything the notch can read or change. The main window implements it, so both views
// share one task service, one undo step and one set of timers.
class NotchHost {
public:
    virtual ~NotchHost()=default;
    virtual NotchSnapshot notchSnapshot()=0;
    virtual Counts notchCounts()=0;
    virtual std::vector<Task> notchTasks(Filter filter,int offset,int limit)=0;
    virtual std::vector<Task> notchFind(const std::wstring& text,int limit)=0;
    virtual std::vector<NotchFeature> notchFeatures()=0;
    virtual void notchRun(int feature,POINT menuAt)=0;
    virtual void notchDelete(TaskId id)=0;
    virtual void notchEdit(TaskId id)=0;
    virtual void notchComplete(TaskId id)=0;
    virtual void notchStar(TaskId id)=0;
    virtual void notchAdd(const NewTask& task)=0;
    virtual TaskId notchDuplicate(const std::wstring& title,std::int64_t dueAt)=0;
    virtual bool notchCanUndo()=0;
    virtual void notchUndo()=0;
    virtual void notchOpenTask(TaskId id)=0; // zero opens the workspace unchanged
    virtual void notchOpenActivity(NotchActivity activity)=0;
    virtual FocusTimer& notchFocus()=0;
    virtual FocusDurations notchDurations()=0;
    virtual FocusDay notchFocusToday()=0;
    virtual void notchStartFocus(TaskId id,const std::wstring& title,const FocusDurations& durations)=0;
    virtual void notchFocusChanged()=0;
    virtual void notchHide()=0;
};
class NotchWindow {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    explicit NotchWindow(NotchHost& host);
    ~NotchWindow();
    // reference selects the monitor. Showing never takes focus.
    void enable(bool on,HWND reference);
    bool enabled() const;
    bool open() const;
    void refresh(); // tasks, counts or settings changed
    void tick();    // once a second, and after any activity change
    void capture(HWND reference); // opens quick entry, temporarily when the notch is off
    void focusSetup(TaskId id,const std::wstring& title,HWND reference);
    void showFocus();
    void showFeatures(HWND reference);            // everything Perch can do, with search
    void showList(Filter filter,HWND reference);
    void captureText(const std::wstring& text,HWND reference); // adds words to the draft
    void collapse(bool returnFocus);
    bool translate(MSG& message);
    HWND handle() const;
};
}
