#pragma once
#include "../application/notch_presenter.h"
#include "../application/notch_features.h"
#include "../application/media_clock.h"
#include "../platform/windows_util.h"
#include <memory>
#include <vector>

namespace dayapp {
// Everything the notch can read or change. The background window implements it and owns the
// task service, the undo step and every timer, so they outlive any open view.
class NotchHost {
public:
    virtual ~NotchHost()=default;
    virtual NotchSnapshot notchSnapshot()=0;
    virtual Counts notchCounts()=0;
    // With search text, every matching task counts, finished ones included.
    virtual std::vector<Task> notchTasks(Filter filter,const std::wstring& search,int offset,int limit)=0;
    virtual int notchMatches(const std::wstring& search)=0;
    virtual std::vector<NotchFeature> notchFeatures()=0;
    virtual void notchRun(int feature,POINT menuAt)=0;
    virtual void notchDelete(TaskId id)=0;
    virtual void notchComplete(TaskId id)=0;
    virtual void notchStar(TaskId id)=0;
    virtual void notchAdd(const NewTask& task)=0;
    virtual TaskId notchDuplicate(const std::wstring& title,std::int64_t dueAt)=0;
    virtual bool notchCanUndo()=0;
    virtual void notchUndo()=0;
    virtual void notchOpenTask(TaskId id)=0;          // every detail, in the editor
    virtual bool notchCompose(const NewTask& task)=0; // the same for a task that is not saved yet; false when unsaved work came first
    virtual bool notchResume()=0;                     // reopens unsaved details, if there are any
    virtual bool notchToolClosed(HWND tool)=0;        // true when something else was opened instead
    virtual bool notchExpanded()=0;                   // the long task list
    virtual void notchExpand(bool on)=0;
    virtual void notchOpenActivity(NotchActivity activity)=0;
    virtual void notchOpenExtra(int id){(void)id;}       // a click on what a feature shows in the notch
    virtual FocusTimer& notchFocus()=0;
    virtual FocusDurations notchDurations()=0;
    virtual FocusDay notchFocusToday()=0;
    virtual void notchStartFocus(TaskId id,const std::wstring& title,const FocusDurations& durations)=0;
    virtual void notchFocusChanged()=0;
    virtual void notchMedia(MediaCommand command)=0;  // to the app that plays
    virtual void notchShelve(const std::vector<std::wstring>& paths)=0; // files dropped on the notch
    virtual bool notchFollowsScreen()=0;              // moves to the screen in use while closed
    virtual void notchHide()=0;
    virtual void notchExit()=0;                       // asks first when something is running or unsaved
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
    bool showing(HWND tool) const;
    void refresh(); // tasks, counts or settings changed
    void tick();    // once a second, and after any activity change
    void drawLogo(); // while the logo moves
    void capture(HWND reference); // opens quick entry, temporarily when the notch is off
    void focusSetup(TaskId id,const std::wstring& title,HWND reference);
    void showFocus();
    void showFeatures(HWND reference);            // the categories and their tiles
    void showSearch(HWND reference);
    void showList(Filter filter,HWND reference);
    void showTasks(HWND reference);
    // Creates the notch when needed. Tools are created as children of the returned window.
    HWND prepare(HWND reference);
    // Opens a tool inside the notch. feature is its entry in the list above, which decides the category and the tab;
    // 0 for a tool of its own, such as the task editor. Some tools stay open when another app is used.
    void showTool(HWND tool,HWND focus,int feature,bool keepOpen=false);
    void say(const std::wstring& text,bool error); // a line in the open notch
    void collapse(bool returnFocus);
    bool translate(MSG& message);
    HWND handle() const;
};
}
