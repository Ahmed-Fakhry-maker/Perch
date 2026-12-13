#pragma once
#include "../platform/windows_util.h"
#include <functional>
#include <memory>

namespace dayapp {
class GoogleClock;
class LocalCalendarWindow {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    explicit LocalCalendarWindow(GoogleClock& clock);
    ~LocalCalendarWindow();
    // Creates the panel inside parent when needed. Returns the control that should have the keyboard.
    HWND show(HWND parent,SYSTEMTIME initial,std::function<void(SYSTEMTIME)> apply,bool useCurrentTime=false);
    HWND handle() const;
    bool translate(MSG& message);
};
}
