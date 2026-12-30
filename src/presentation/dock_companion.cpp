#include "companions.h"
#include "dock_window.h"
#include "settings_window.h"
#include "theme.h"
#include "../platform/taskbar.h"

namespace dayapp {
namespace {
enum Feature { OpenDock = 1800, ToggleDock, ToggleTaskbar };
enum Control { DockOn = 1811, TaskbarOff, Previews, MakeRoom, Glass };
struct DockState { bool dock = false, taskbar = false; DockWindow::Options options; };

class DockCompanion : public Companion {
    DockState state_;
    DockModel model_;
    std::unique_ptr<WindowList> list_;
    std::unique_ptr<TaskbarControl> taskbar_;
    SettingsWindow panel_;
    std::unique_ptr<DockWindow> dock_;
    std::wstring problem_;
    bool restorePending_ = false; // the taskbar is to be put back once Windows has one again
public:
    explicit DockCompanion(CompanionContext& context)
        : Companion(context), list_(makeWindowList(context.options.controlSystem)), taskbar_(makeTaskbarControl(context.options.controlSystem)),
          panel_(L"Perch.DockSettings", L"Dock", 2, {
              {SettingItem::Toggle, DockOn, ui::Icon::ShowDock, L"Show the dock", L"The programs you keep and the ones that are open, at the bottom of the screen. Click one to switch to it; right-click to keep it or close it. Drag a kept one to change its place."},
              {SettingItem::Toggle, TaskbarOff, ui::Icon::HideTaskbar, L"Hide the Windows taskbar", L"While the dock shows. Perch puts it back when the dock goes, when Perch closes, and if Perch stops unexpectedly."},
              {SettingItem::Toggle, Previews, ui::Icon::Window, L"Show previews of windows"},
              {SettingItem::Toggle, MakeRoom, ui::Icon::Dock, L"Step aside for windows", L"The dock hides when a window needs its place"},
              {SettingItem::Toggle, Glass, ui::Icon::Glass, L"Glass look", L"See the screen behind the dock, softly blurred. Needs Windows' transparency effects; high contrast keeps it solid."}},
              [this] { return states(); }, [this](int id, int) { change(id); }) {}
    SettingsWindow::States states() const {
        return {{DockOn, {state_.dock}}, {TaskbarOff, {state_.taskbar, state_.dock}}, {Previews, {state_.options.previews}}, {MakeRoom, {state_.options.makeRoom}}, {Glass, {state_.options.glass}}};
    }
    void change(int id) {
        bool& on = id == DockOn ? state_.dock : id == TaskbarOff ? state_.taskbar : id == Previews ? state_.options.previews : id == Glass ? state_.options.glass : state_.options.makeRoom;
        on = !on; changed(id);
        if (id == DockOn || id == TaskbarOff) panel_.report(note(), !problem_.empty());
    }
    void showPanel() { context_.show(panel_, OpenDock); if (!problem_.empty()) panel_.report(problem_, true); }
    void start() override {
        auto& store = context_.store;
        state_.dock = store.flag(L"Dock", false);
        state_.taskbar = store.flag(L"DockTaskbar", false);
        state_.options.previews = store.flag(L"DockPreviews", true);
        state_.options.makeRoom = store.flag(L"DockMakeRoom", true);
        state_.options.glass = store.flag(L"DockGlass", false);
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
            actions.move = [this](std::size_t from, std::size_t to) {
                if (model_.move(from, to)) context_.store.set(L"DockPinned", model_.saved());
            };
            actions.settings = [this] { showPanel(); };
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
        store.set(L"DockGlass", state_.options.glass ? 1 : 0);
        if (id == DockOn || id == TaskbarOff) {
            showDock(state_.dock);
            if (state_.dock && state_.taskbar) hideTaskbar(); else { restoreTaskbar(); problem_.clear(); }
        }
        if (dock_ && state_.dock) dock_->refresh();
        panel_.update();
        context_.host.extrasChanged();
    }
    void features(std::vector<NotchFeature>& list) const override {
        list.push_back(feature(OpenDock, ui::Icon::Dock, NotchCategory::Settings, L"Dock", L"apps programs launcher bar windows taskbar previews switch pin glass blur transparent \u0634\u0631\u064A\u0637 \u0627\u0644\u0628\u0631\u0627\u0645\u062C", onOff(state_.dock)).tile(4, L"Dock", true));
        list.push_back(feature(ToggleDock, ui::Icon::ShowDock, NotchCategory::Settings, L"Show the dock", L"apps programs bar bottom", onOff(state_.dock)));
        list.push_back(feature(ToggleTaskbar, ui::Icon::HideTaskbar, NotchCategory::Settings, L"Hide the taskbar", L"taskbar windows bar bottom full screen", state_.dock ? onOff(state_.taskbar) : L"Needs the dock"));
    }
    bool run(int id) override {
        if (id == OpenDock) { showPanel(); return true; }
        if (id == ToggleDock) {
            state_.dock = !state_.dock; changed(DockOn);
            context_.host.extrasNotice(state_.dock ? L"The dock is at the bottom of the screen." : state_.taskbar ? L"The dock is off, and the taskbar is back." : L"The dock is off.", false);
            return true;
        }
        if (id == ToggleTaskbar) {
            if (!state_.dock) { context_.show(panel_, OpenDock); panel_.report(L"Turn the dock on first: the taskbar only hides while the dock shows.", false); return true; }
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
