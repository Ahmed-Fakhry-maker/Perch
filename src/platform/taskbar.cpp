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
// Explorer shows the taskbar again a moment after auto-hide is turned on (about 0.1 s on Windows 10),
// undoing the hide. So for a few seconds after hiding, it is hidden again whenever it shows.
ULONGLONG settleUntil = 0;
UINT_PTR settleTimer = 0;
void stopSettling() { if (settleTimer) { KillTimer(nullptr, settleTimer); settleTimer = 0; } }
void CALLBACK settle(HWND, UINT, UINT_PTR, DWORD) {
    if (GetTickCount64() >= settleUntil) stopSettling();
    else showBars(false);
}
void keepHidden() {
    settleUntil = GetTickCount64() + 5000;
    if (!settleTimer) settleTimer = SetTimer(nullptr, 0, 100, settle);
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
    ~RealTaskbar() override { stopSettling(); stopGuard(false); }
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
        stopSettling();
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
