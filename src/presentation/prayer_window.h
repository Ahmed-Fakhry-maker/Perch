#pragma once
#include "../platform/windows_util.h"
#include <cstdint>
#include <memory>

namespace dayapp {
class GoogleClock;
struct PrayerAlert {
    int index=-1;
    std::int64_t utc=0;
    std::wstring title,body;
};
class PrayerWindow {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    PrayerWindow(GoogleClock& clock,const std::wstring& directory);
    ~PrayerWindow();
    void attach(HWND button);
    void tick();
    // The next alert to show now. It stays due until acknowledged.
    bool due(PrayerAlert& alert);
    void acknowledge(const PrayerAlert& alert);
    // Plays adhan.mp3 from the data folder when present, otherwise the built-in recording.
    bool playAdhan();
    void stopAdhan();
    void show(HWND owner);
    bool translate(MSG& message);
    const std::wstring& summary() const;
    bool remindersEnabled() const;
    bool remindersConfigured() const; // a city is set and its times are available
};
}
