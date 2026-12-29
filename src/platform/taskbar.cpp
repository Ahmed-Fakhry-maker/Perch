#include "taskbar.h"
#include <shellapi.h>
#include <cwchar>

namespace dayapp {
namespace {
std::wstring guardEvent(unsigned long process) { return L"Local\\Perch.TaskbarRestored." + std::to_wstring(process); }
// The main taskbar and those on other screens.
void showBars(bool show) {
    for (HWND bar = FindWindowExW(nullptr, nullptr, L"Shell_TrayWnd", nullptr); bar; bar = FindWindowExW(nullptr, bar, L"Shell_TrayWnd", nullptr)) ShowWindow(bar, show ? SW_SHOWNA : SW_HIDE);
    for (HWND bar = FindWindowExW(nullptr, nullptr, L"Shell_SecondaryTrayWnd", nullptr); bar; bar = FindWindowExW(nullptr, bar, L"Shell_SecondaryTrayWnd", nullptr)) ShowWindow(bar, show ? SW_SHOWNA : SW_HIDE);
}
bool setState(int state) {
    APPBARDATA bar{sizeof(bar)};
    bar.hWnd = FindWindowW(L"Shell_TrayWnd", nullptr);
    if (!bar.hWnd || state < 0) return false;
    bar.lParam = state;
    SHAppBarMessage(ABM_SETSTATE, &bar);
    return true;
}
bool putBack(int state) { bool done = setState(state); showBars(true); return done; }
bool isBar(HWND window) {
    wchar_t kind[32]{};
    GetClassNameW(window, kind, 32);
    return !wcscmp(kind, L"Shell_TrayWnd") || !wcscmp(kind, L"Shell_SecondaryTrayWnd");
}
// Explorer shows the taskbar again now and then while it is meant to be hidden: about 0.1 s after
// auto-hide is turned on, and at other times too. While the dock hides it, Perch hides it again as soon
// as it shows: at once when Windows reports it, and by a check every 0.1 s for the first 5 s, then every
// second, for any showing Windows does not report.
void hideShown() {
    for (const wchar_t* kind : {L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd"})
        for (HWND bar = FindWindowExW(nullptr, nullptr, kind, nullptr); bar; bar = FindWindowExW(nullptr, bar, kind, nullptr))
            if (IsWindowVisible(bar)) ShowWindowAsync(bar, SW_HIDE);
}
ULONGLONG fastUntil = 0;
UINT_PTR checkTimer = 0;
HWINEVENTHOOK showHook = nullptr;
void CALLBACK check(HWND, UINT, UINT_PTR, DWORD) {
    hideShown();
    if (fastUntil && GetTickCount64() >= fastUntil) {
        fastUntil = 0;
        KillTimer(nullptr, checkTimer);
        checkTimer = SetTimer(nullptr, 0, 1000, check);
    }
}
void CALLBACK shown(HWINEVENTHOOK, DWORD, HWND window, LONG object, LONG child, DWORD, DWORD) {
    if (window && object == OBJID_WINDOW && child == CHILDID_SELF && isBar(window)) ShowWindowAsync(window, SW_HIDE);
}
void stopKeeping() {
    if (checkTimer) { KillTimer(nullptr, checkTimer); checkTimer = 0; }
    if (showHook) { UnhookWinEvent(showHook); showHook = nullptr; }
    fastUntil = 0;
}
// Called again when Explorer restarts, so the watch follows the new Explorer.
void keepHidden() {
    stopKeeping();
    fastUntil = GetTickCount64() + 5000;
    checkTimer = SetTimer(nullptr, 0, 100, check);
    DWORD explorer = 0;
    HWND bar = FindWindowW(L"Shell_TrayWnd", nullptr);
    if (bar && GetWindowThreadProcessId(bar, &explorer) && explorer)
        showHook = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW, nullptr, shown, explorer, 0, WINEVENT_OUTOFCONTEXT);
}

class RealTaskbar : public TaskbarControl {
    HANDLE guard_ = nullptr, restored_ = nullptr;
    bool hidden_ = false;
    void startGuard(int original) {
        stopGuard(false);
        restored_ = CreateEventW(nullptr, TRUE, FALSE, guardEvent(GetCurrentProcessId()).c_str());
        if (restored_) ResetEvent(restored_); // an earlier guard may still hold it, already set
        wchar_t self[MAX_PATH * 2]{};
        if (!restored_ || !GetModuleFileNameW(nullptr, self, MAX_PATH * 2)) return;
        std::wstring command = L"\"" + std::wstring(self) + L"\" --taskbar-guard " + std::to_wstring(GetCurrentProcessId()) + L" " + std::to_wstring(original);
        STARTUPINFOW start{sizeof(start)}; PROCESS_INFORMATION started{};
        if (CreateProcessW(self, &command[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &start, &started)) {
            CloseHandle(started.hThread); guard_ = started.hProcess;
        }
    }
    // restoredNow: the guard ends without touching anything. Otherwise it stays, and puts the taskbar back once Perch has gone.
    void stopGuard(bool restoredNow) {
        if (restored_ && restoredNow) {
            SetEvent(restored_);
            if (guard_) WaitForSingleObject(guard_, 2000);
        }
        if (guard_) { CloseHandle(guard_); guard_ = nullptr; }
        if (restored_) { CloseHandle(restored_); restored_ = nullptr; }
    }
public:
    ~RealTaskbar() override { stopKeeping(); stopGuard(false); }
    int state() override {
        APPBARDATA bar{sizeof(bar)};
        bar.hWnd = FindWindowW(L"Shell_TrayWnd", nullptr);
        return bar.hWnd ? static_cast<int>(SHAppBarMessage(ABM_GETSTATE, &bar)) : -1;
    }
    bool hide(int original) override {
        if (original < 0 || !FindWindowW(L"Shell_TrayWnd", nullptr)) return false;
        startGuard(original);
        setState(ABS_AUTOHIDE | (original & ABS_ALWAYSONTOP)); // windows use the whole screen
        showBars(false);
        keepHidden();
        hidden_ = true;
        return true;
    }
    bool restore(int original) override {
        stopKeeping();
        bool done = putBack(original);
        stopGuard(true);
        hidden_ = false;
        return done;
    }
    bool hidden() override {
        HWND bar = FindWindowW(L"Shell_TrayWnd", nullptr);
        return hidden_ && bar && !IsWindowVisible(bar);
    }
};
class StandInTaskbar : public TaskbarControl {
    bool hidden_ = false;
public:
    int state() override { return ABS_ALWAYSONTOP; }
    bool hide(int) override { hidden_ = true; return true; }
    bool restore(int) override { hidden_ = false; return true; }
    bool hidden() override { return hidden_; }
};
}
std::unique_ptr<TaskbarControl> makeTaskbarControl(bool real) {
    if (real) return std::unique_ptr<TaskbarControl>(new RealTaskbar);
    return std::unique_ptr<TaskbarControl>(new StandInTaskbar);
}
bool taskbarGuardArguments(const std::wstring& commandLine, unsigned long& process, int& state) {
    auto at = commandLine.find(L"--taskbar-guard ");
    if (at == std::wstring::npos) return false;
    unsigned long p = 0; int s = -1; wchar_t extra = 0;
    if (swscanf_s(commandLine.c_str() + at + 16, L"%lu %d %c", &p, &s, &extra, 1) != 2 || !p || s < 0) return false;
    process = p; state = s;
    return true;
}
int runTaskbarGuard(unsigned long process, int state) {
    HANDLE watched = OpenProcess(SYNCHRONIZE, FALSE, process);
    HANDLE restored = OpenEventW(SYNCHRONIZE, FALSE, guardEvent(process).c_str());
    if (!watched) { if (restored) CloseHandle(restored); return 1; } // already gone: Perch's next start puts it back
    HANDLE both[] = {watched, restored};
    DWORD woke = WaitForMultipleObjects(restored ? 2 : 1, both, FALSE, INFINITE);
    if (woke == WAIT_OBJECT_0 && !(restored && WaitForSingleObject(restored, 0) == WAIT_OBJECT_0)) putBack(state);
    CloseHandle(watched);
    if (restored) CloseHandle(restored);
    return 0;
}
}
