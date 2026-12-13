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
    void show(HWND owner,SYSTEMTIME initial,std::function<void(SYSTEMTIME)> apply,bool useCurrentTime=false);
    bool translate(MSG& message);
};
}
