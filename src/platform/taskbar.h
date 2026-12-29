#pragma once
#include "windows_util.h"
#include <memory>
#include <string>

namespace dayapp {
// Hides the Windows taskbar while the dock is on, hiding it again whenever Windows shows it, and always
// puts it back: when asked, when Perch closes, and, through a small guard copy of Perch, when Perch stops
// unexpectedly.
class TaskbarControl {
public:
    virtual ~TaskbarControl() = default;
    virtual int state() = 0;               // how the taskbar is set now (auto-hide and the like), or -1 when there is none
    virtual bool hide(int original) = 0;   // original: the state to put back, kept by the guard too
    virtual bool restore(int original) = 0; // false when there is no taskbar to put back, as during sign-in or shutdown
    virtual bool hidden() = 0;
};
// real: this computer's taskbar. Otherwise a stand-in that changes nothing, for tests.
std::unique_ptr<TaskbarControl> makeTaskbarControl(bool real);
// "--taskbar-guard <process> <state>": what the guard copy of Perch is started with.
bool taskbarGuardArguments(const std::wstring& commandLine, unsigned long& process, int& state);
// Runs the guard: waits for the process to end, then puts the taskbar back unless Perch already did.
int runTaskbarGuard(unsigned long process, int state);
}
