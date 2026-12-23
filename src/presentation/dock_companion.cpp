#include "companions.h"
#include "dock_window.h"
#include "panel.h"
#include "theme.h"
#include "../platform/taskbar.h"

namespace dayapp {
namespace {
enum Feature { OpenDock = 1800, ToggleDock, ToggleTaskbar };
enum Control { DockOn = 1811, TaskbarOff, Previews, MakeRoom };
struct DockState { bool dock = false, taskbar = false; DockWindow::Options options; };

class DockSettings : public ui::Panel {
    DockState& state_;
    std::function<void(int)> changed_;
    HWND title_ = nullptr, on_ = nullptr, about_ = nullptr, taskbar_ = nullptr, promise_ = nullptr, previews_ = nullptr, room_ = nullptr, status_ = nullptr;
    std::wstring note_;
public:
    DockSettings(DockState& state, std::function<void(int)> changed) : Panel(L"Perch.DockSettings", L"Dock"), state_(state), changed_(std::move(changed)) {}
    void update(const std::wstring& note) {
        note_ = note;
        if (!window_) return;
        setChecked(on_, state_.dock); setChecked(taskbar_, state_.taskbar);
        setChecked(previews_, state_.options.previews); setChecked(room_, state_.options.makeRoom);
        for (HWND box : {taskbar_, previews_, room_}) EnableWindow(box, state_.dock);
        say(note_);
    }
private:
    void build() override {
        title_ = label(L"Dock", Font::Title);
        on_ = check(L"Show the dock at the bottom of the screen", DockOn, state_.dock);
        about_ = label(L"The programs you keep and the ones that are open, with previews of their windows. Click one to switch to it; right-click to keep it in the dock or close it.", Font::Small);
        taskbar_ = check(L"Hide the Windows taskbar while the dock shows", TaskbarOff, state_.taskbar);
        promise_ = label(L"Perch puts the taskbar back when the dock goes, when Perch closes, and if Perch stops unexpectedly. The Windows key and Alt+Tab keep working.", Font::Small);
        previews_ = check(L"Show previews of windows", Previews, state_.options.previews);
        room_ = check(L"Step aside when a window needs the space", MakeRoom, state_.options.makeRoom);
        status_ = label(L"", Font::Small);
        useStatus(status_);
    }
    int arrange(int width) override {
        int y = 8;
        place(title_, 0, y, width, 32); y += 42;
        place(on_, 0, y, width, 32); y += 36;
        place(about_, 0, y, width, 58); y += 66;
        place(taskbar_, 0, y, width, 32); y += 36;
        place(promise_, 0, y, width, 58); y += 66;
        place(previews_, 0, y, width, 32); y += 36;
        place(room_, 0, y, width, 32); y += 40;
        place(status_, 0, y, width, 40);
        return y + 44;
    }
    HWND first() override { return on_; }
    void opened() override { update(note_); }
    void command(int id, int code) override {
        if (code != BN_CLICKED) return;
        if (id == DockOn) state_.dock = checked(on_);
        else if (id == TaskbarOff) state_.taskbar = checked(taskbar_);
        else if (id == Previews) state_.options.previews = checked(previews_);
        else if (id == MakeRoom) state_.options.makeRoom = checked(room_);
        else return;
        changed_(id);
    }
};

class DockCompanion : public Companion {
    DockState state_;
    DockModel model_;
    std::unique_ptr<WindowList> list_;
    std::unique_ptr<TaskbarControl> taskbar_;
    DockSettings panel_;
    std::unique_ptr<DockWindow> dock_;
    std::wstring problem_;
    bool restorePending_ = false; // the taskbar is to be put back once Windows has one again
public:
    explicit DockCompanion(CompanionContext& context)
        : Companion(context), list_(makeWindowList(context.options.controlSystem)), taskbar_(makeTaskbarControl(context.options.controlSystem)),
          panel_(state_, [this](int id) { changed(id); }) {}
    void start() override {
        auto& store = context_.store;
        state_.dock = store.flag(L"Dock", false);
        state_.taskbar = store.flag(L"DockTaskbar", false);
        state_.options.previews = store.flag(L"DockPreviews", true);
        state_.options.makeRoom = store.flag(L"DockMakeRoom", true);
        model_.load(store.text(L"DockPinned"));
        if (state_.dock) showDock(true);
        if (state_.dock && state_.taskbar) hideTaskbar();
        else restoreTaskbar(); // left hidden by a Perch that stopped, and a guard that could not help
    }
    // The taskbar's own setting from before, kept until it is put back, so nothing can lose it.
    int original() const { return context_.store.integer(L"TaskbarRestore", 0) - 1; }
    void hideTaskbar() {
        problem_.clear();
        int before = original();
        if (before < 0) {
            before = taskbar_->state();
            if (before < 0) { problem_ = L"Windows has no taskbar to hide right now."; return; }
            context_.store.set(L"TaskbarRestore", before + 1);
        }
        if (!taskbar_->hide(before)) problem_ = L"The taskbar could not be hidden.";
    }
    void restoreTaskbar() {
        int before = original();
        restorePending_ = false;
        if (before < 0) return;
        if (taskbar_->restore(before)) context_.store.set(L"TaskbarRestore", 0);
        else restorePending_ = true; // kept, so the next start puts it back too
    }
    void tick() override { if (restorePending_ && !(state_.dock && state_.taskbar)) restoreTaskbar(); }
    void showDock(bool on) {
        if (on && !dock_) {
            DockWindow::Actions actions;
            actions.pin = [this](const std::wstring& path, bool pin) {
                if (pin) model_.pin(path); else model_.unpin(path);
                context_.store.set(L"DockPinned", model_.saved());
            };
            actions.settings = [this] { context_.show(panel_, OpenDock); panel_.update(note()); };
            actions.taskbarCreated = [this] { if (state_.dock && state_.taskbar) hideTaskbar(); }; // Explorer started again
            dock_.reset(new DockWindow(*list_, model_, state_.options, actions));
        }
        if (dock_) dock_->show(on);
    }
    std::wstring note() const {
        if (!problem_.empty()) return problem_;
        if (state_.dock && state_.taskbar && taskbar_->hidden()) return L"The taskbar is hidden. Perch puts it back when the dock goes or Perch closes.";
        return L"";
    }
    void changed(int id) {
        auto& store = context_.store;
        store.set(L"Dock", state_.dock ? 1 : 0); store.set(L"DockTaskbar", state_.taskbar ? 1 : 0);
        store.set(L"DockPreviews", state_.options.previews ? 1 : 0); store.set(L"DockMakeRoom", state_.options.makeRoom ? 1 : 0);
        if (id == DockOn || id == TaskbarOff) {
            showDock(state_.dock);
            if (state_.dock && state_.taskbar) hideTaskbar(); else { restoreTaskbar(); problem_.clear(); }
        }
        if (dock_ && state_.dock) dock_->refresh();
        panel_.update(note());
        context_.host.extrasChanged();
    }
    void features(std::vector<NotchFeature>& list) const override {
        list.push_back(feature(OpenDock, ui::Icon::Dock, NotchCategory::Settings, L"Dock", L"apps programs launcher bar windows taskbar previews switch pin \u0634\u0631\u064A\u0637 \u0627\u0644\u0628\u0631\u0627\u0645\u062C", onOff(state_.dock)).tile(4, L"Dock", true));
        list.push_back(feature(ToggleDock, ui::Icon::ShowDock, NotchCategory::Settings, L"Show the dock", L"apps programs bar bottom", onOff(state_.dock)));
        list.push_back(feature(ToggleTaskbar, ui::Icon::HideTaskbar, NotchCategory::Settings, L"Hide the taskbar", L"taskbar windows bar bottom full screen", state_.dock ? onOff(state_.taskbar) : L"Needs the dock"));
    }
    bool run(int id) override {
        if (id == OpenDock) { context_.show(panel_, OpenDock); panel_.update(note()); return true; }
        if (id == ToggleDock) {
            state_.dock = !state_.dock; changed(DockOn);
            context_.host.extrasNotice(state_.dock ? L"The dock is at the bottom of the screen." : state_.taskbar ? L"The dock is off, and the taskbar is back." : L"The dock is off.", false);
            return true;
        }
        if (id == ToggleTaskbar) {
            if (!state_.dock) { context_.show(panel_, OpenDock); panel_.update(L"Turn the dock on first: the taskbar only hides while the dock shows."); return true; }
            state_.taskbar = !state_.taskbar; changed(TaskbarOff);
            context_.host.extrasNotice(state_.taskbar ? (problem_.empty() ? L"The taskbar is hidden while the dock shows." : problem_) : L"The taskbar is back.", !problem_.empty());
            return true;
        }
        return false;
    }
    bool translate(MSG& message) override { return panel_.translate(message); }
    void stop() override {
        restoreTaskbar(); // the setting stays, so the next start hides it again
        dock_.reset();
    }
};
}
std::unique_ptr<Companion> makeDockCompanion(CompanionContext& context) { return std::unique_ptr<Companion>(new DockCompanion(context)); }
}
