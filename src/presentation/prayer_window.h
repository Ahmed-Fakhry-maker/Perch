#pragma once
#include "../platform/windows_util.h"
#include <memory>

namespace dayapp {
class GoogleClock;
class PrayerWindow {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    PrayerWindow(GoogleClock& clock,const std::wstring& directory);
    ~PrayerWindow();
    void attach(HWND button);
    void tick();
    void remind(HWND owner);
    void show(HWND owner);
    bool translate(MSG& message);
    const std::wstring& summary() const;
    bool remindersEnabled() const;
};
}
