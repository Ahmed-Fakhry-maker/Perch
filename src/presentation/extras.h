#pragma once
#include "../application/notch_features.h"
#include "../application/notch_presenter.h"
#include "../platform/windows_util.h"
#include <memory>

namespace dayapp {
class CardStack;
class PrayerWindow;
// The companions' settings that Perch's settings screens show too.
enum class ExtraSetting { Ramadan = 702, Water = 804, SystemInNotch = 902, BatteryWarnings, PrivacyDot = 1004, Downloads = 1300, WeatherInNotch = 1501,
                          LyricsInNotch = 1601, BirdOptions = 1700, Bird, Dock = 1800 };
// What the companion features need from the window that keeps Perch running.
struct ExtrasHost {
    virtual ~ExtrasHost() = default;
    virtual HWND extrasParent() = 0;                                   // gets the notch ready for a tool
    virtual void extrasShow(HWND tool, HWND focus, int feature, bool keepOpen) = 0;
    virtual void extrasNotice(const std::wstring& text, bool error) = 0; // in the notch while open, otherwise on a card
    virtual CardStack& extrasCards() = 0;
    virtual void extrasChanged() = 0;                                  // the notch has something new to show
    virtual void extrasShelve(const std::vector<std::wstring>& paths) = 0; // puts files on the file shelf
    virtual void extrasExit() {}                                       // asks first when something is running or unsaved
    virtual void extrasRun(int id) { (void)id; }                       // one feature, as if chosen in the notch
};
struct ExtrasOptions {
    // Tests never change volume, brightness, radios or the taskbar, keep the PC awake, read the
    // clipboard, or get cards about the battery of the computer they run on.
    bool controlSystem = false;
    bool network = false;       // tests never ask for the weather, lyrics or updates
};
// The companion features: tasbih and the prayer log, timers, system controls, captures and the dock.
// Each is one entry in the notch's feature list, so it is found the same way as everything else.
class Extras {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    Extras(ExtrasHost& host, const std::wstring& directory, PrayerWindow& prayers, ExtrasOptions options);
    ~Extras();
    void start();                                        // once the main window exists
    void features(std::vector<NotchFeature>& list) const; // adds its entries to the notch's list
    bool run(int id, POINT menuAt);                      // false when the id is not one of its features
    void open(int id);                                   // a click on what it shows in the notch
    void tick();                                         // every second
    void snapshot(NotchSnapshot& snapshot);              // what the closed notch may show
    bool translate(MSG& message);
    std::vector<std::wstring> running() const;           // what exiting would stop, such as "2 timers"
    void stop();                                         // before exit: gives back everything it changed
};
}
