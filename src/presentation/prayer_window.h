#pragma once
#include "../platform/windows_util.h"
#include <cstdint>
#include <memory>
#include <vector>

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
    void restore(); // reads the saved city and starts the summary
    void tick();
    // The next alert to show now. It stays due until acknowledged.
    bool due(PrayerAlert& alert);
    void acknowledge(const PrayerAlert& alert);
    // The Friday whose Surat Al-Kahf reminder is due now, or zero. It stays due until answered or Maghrib.
    int kahfDue();
    void answerKahf(int day);
    // Plays adhan.mp3 from the data folder when present, otherwise the built-in recording.
    bool playAdhan();
    void stopAdhan();
    // Prayer time reminders. Turning them on again restores the last timing. False when no city is set.
    bool adhanOn() const;
    bool turnAdhan(bool on);
    // How long before a prayer they come, as a place in reminderLeads(). It is kept while they are off.
    static std::vector<std::wstring> reminderLeads();
    int reminderLead() const;
    void chooseReminderLead(int place);
    // The Friday reminder to read Surat Al-Kahf. False when no city is set.
    bool kahfOn() const;
    bool turnKahf(bool on);
    // Creates the panel inside parent when needed. Returns the control that should have the keyboard.
    HWND show(HWND parent);
    HWND handle() const;
    bool translate(MSG& message);
    const std::wstring& summary() const;
    bool remindersEnabled() const;
    bool remindersConfigured() const; // a city is set and its times are available
    // Suhoor and iftar times in place of the next prayer, during Ramadan.
    bool ramadanOn() const;
    void turnRamadan(bool on);
};
}
