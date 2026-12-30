// Opens the companion tools in the real notch with disposable data, the way a person would.
// No network, no sound, and nothing that changes Windows: keeping awake is a stand-in here.
#include "../src/platform/prayer_location.h"
#include "../src/platform/task_time.h"
#include "../src/platform/text_file.h"
#include "../src/infrastructure/sqlite_repository.h"
#include "../src/presentation/window.h"
#include "../src/presentation/motion.h"
#include "fit.h"
#include "snapshot.h"
#include <gdiplus.h>
#include <commctrl.h>
#include <psapi.h>
#include <iostream>

using namespace dayapp;
namespace {
int checks = 0;
void expect(bool ok, const char* message) { ++checks; if (!ok) throw std::runtime_error(message); }
HWND find(const wchar_t* className) {
    for (HWND w = GetTopWindow(nullptr); w; w = GetWindow(w, GW_HWNDNEXT)) {
        if (GetWindowThreadProcessId(w, nullptr) != GetCurrentThreadId()) continue;
        wchar_t name[100]{}; GetClassNameW(w, name, 100);
        if (std::wstring(name) == className && IsWindowVisible(w)) return w;
    }
    return nullptr;
}
void pump(MainWindow& app, int milliseconds) {
    auto end = GetTickCount64() + milliseconds;
    while (GetTickCount64() < end || (milliseconds >= 300 && !ui::Motion::shared().idle() && GetTickCount64() < end + 5000)) {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            // The notch closes when another app is used. Someone working meanwhile must not stop these tests.
            if (message.message == WM_APP + 1 && message.hwnd == find(L"Perch.Notch")) continue;
            if (!app.translate(message)) { TranslateMessage(&message); DispatchMessageW(&message); }
        }
        Sleep(5);
    }
}
// Pumps until the condition holds, for up to three seconds, so a busy computer does not fail a check.
template <class Condition> bool settle(MainWindow& app, Condition condition) {
    for (int waited = 0; waited < 3000 && !condition(); waited += 25) pump(app, 25);
    return condition();
}
HWND panel(HWND notch, const wchar_t* className) {
    HWND tool = FindWindowExW(notch, nullptr, className, nullptr); return tool && IsWindowVisible(tool) ? tool : nullptr;
}
void click(HWND parent, int id) { SendMessageW(parent, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), reinterpret_cast<LPARAM>(GetDlgItem(parent, id))); }
// A real click, so a checkbox changes before its parent hears about it.
void press(HWND parent, int id) { SendMessageW(GetDlgItem(parent, id), BM_CLICK, 0, 0); }
bool hasText(HWND parent, const std::wstring& start) {
    for (HWND child = GetWindow(parent, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
        if (IsWindowVisible(child) && windowText(child).compare(0, start.size(), start) == 0) return true;
    return false;
}
void choose(HWND parent, int id, int index) {
    HWND combo = GetDlgItem(parent, id);
    SendMessageW(combo, CB_SETCURSEL, index, 0);
    SendMessageW(parent, WM_COMMAND, MAKEWPARAM(id, CBN_SELCHANGE), reinterpret_cast<LPARAM>(combo));
}
void checkFit(HWND content, const std::string& name) { checks += checkControls(content, name, true); }
std::wstring extra(const std::wstring& directory, const wchar_t* key) {
    wchar_t value[2048]{}; GetPrivateProfileStringW(L"Extras", key, L"", value, 2048, (directory + L"\\settings.ini").c_str()); return value;
}
struct Notch {
    MainWindow& app; HWND notch; HWND finder() const { return GetDlgItem(notch, 3030); }
    HWND open(const wchar_t* feature, const wchar_t* className) {
        // A busy computer can miss a step: try again until the search box shows, then wait for its answer.
        for (int tries = 0; tries < 4 && (tries == 0 || !IsWindowVisible(finder())); ++tries) { click(notch, 3002); pump(app, 320); click(notch, 3039); pump(app, 320); }
        SetWindowTextW(finder(), feature);
        auto first = [&] { return windowText(GetDlgItem(notch, LOWORD(SendMessageW(notch, DM_GETDEFID, 0, 0)))); }; // what Enter opens
        if (!settle(app, [&] { return first().find(feature) == 0; })) { SetWindowTextW(finder(), L""); SetWindowTextW(finder(), feature); settle(app, [&] { return first().find(feature) == 0; }); }
        expect(first().find(feature) == 0, ("first result for " + toUtf8(feature) + " is " + toUtf8(first()) + ", with " + toUtf8(windowText(finder())) +
                                            (IsWindowVisible(finder()) ? " in the search box" : " in a hidden search box")).c_str());
        // Enter in the search box, as a person would. It also gives this thread the keyboard,
        // so the focus check does not depend on which app Windows has in front.
        SetFocus(finder()); PostMessageW(finder(), WM_KEYDOWN, VK_RETURN, 0); pump(app, 320);
        HWND tool = className ? panel(notch, className) : nullptr;
        if (className) {
            expect(tool != nullptr, ("the tool opens: " + toUtf8(feature)).c_str());
            auto focus = "the keyboard goes to " + toUtf8(feature) + ", not to the window of class " + [] {
                wchar_t name[64]{}; if (GetFocus()) GetClassNameW(GetFocus(), name, 64); return toUtf8(name); }();
            expect(tool == GetFocus() || IsChild(tool, GetFocus()), focus.c_str());
            expect(IsWindowVisible(GetDlgItem(notch, 3031)) != FALSE, "and a way back");
        }
        return tool;
    }
    void back() { click(notch, 3031); pump(app, 320); }
    void close() { click(notch, 3003); pump(app, 320); }
};
void prayerTools(Notch& n, const std::wstring& directory) {
    // The categories at first: a picture of each, with the tiles and their icons.
    for (int tries = 0; tries < 4 && (tries == 0 || !IsWindowVisible(GetDlgItem(n.notch, 3130))); ++tries) { click(n.notch, 3002); pump(n.app, 320); click(n.notch, 3026); pump(n.app, 320); }
    const wchar_t* pictures[] = {L"tasks", L"day", L"prayer", L"files", L"pc", L"settings"};
    for (int i = 0; i < 6; ++i) { click(n.notch, 3130 + i); pump(n.app, 320); snapshot(n.notch, pictures[i]); }
    click(n.notch, 3132); pump(n.app, 320);
    expect(windowText(GetDlgItem(n.notch, 3102)).find(L"Tasbih") == 0, "the tasbih has its place in Prayer");
    click(n.notch, 3039); pump(n.app, 320);
    // And what some searches list, to see the tools' icons beside the core ones: each feature and setting has its own.
    if (GetEnvironmentVariableW(L"PERCH_SNAPSHOTS", nullptr, 0)) {
        const wchar_t* searches[][2] = {{L"in the notch", L"search-notch"}, {L"sound", L"search-sound"}, {L"screen", L"search-screen"},
                                        {L"clipboard", L"search-clipboard"}, {L"dock", L"search-dock"}, {L"prayer", L"search-prayer"}, {L"weather", L"search-weather"}};
        for (auto& search : searches) { SetWindowTextW(n.finder(), search[0]); pump(n.app, 500); snapshot(n.notch, search[1]); }
        SetWindowTextW(n.finder(), L""); pump(n.app, 300);
    }
    HWND dhikr = n.open(L"Tasbih", L"Perch.Dhikr");
    checkFit(dhikr, "tasbih");
    snapshot(n.notch, L"tasbih");
    for (int i = 0; i < 3; ++i) click(dhikr, 903);
    click(dhikr, 904);
    expect(windowText(GetDlgItem(dhikr, 903)).find(L", 2 of 33") != std::wstring::npos, "counts, and Undo takes one back");
    snapshot(n.notch, L"tasbih-counted");
    PostMessageW(dhikr, WM_KEYDOWN, VK_NEXT, 0); pump(n.app, 50); checkFit(dhikr, "tasbih, choices"); snapshot(n.notch, L"tasbih-choices");
    choose(dhikr, 901, 4); PostMessageW(dhikr, WM_KEYDOWN, VK_PRIOR, 0); pump(n.app, 50);
    expect(windowText(GetDlgItem(dhikr, 903)) == L"Count La ilaha illa Allah, 0 of 100" && IsWindowVisible(GetDlgItem(dhikr, 911)), "another dhikr, with its own target");
    checkFit(dhikr, "tasbih, one dhikr"); snapshot(n.notch, L"tasbih-single");
    click(dhikr, 910); expect(windowText(GetDlgItem(dhikr, 903)).find(L"Allahu Akbar") != std::wstring::npos, "the list beside it changes it too");
    choose(dhikr, 901, 0);
    n.back();
    expect(!panel(n.notch, L"Perch.Dhikr") && IsWindowVisible(n.finder()), "Back returns to the search");
    HWND log = n.open(L"Prayer log", L"Perch.PrayerLog");
    expect(GetFocus() == GetDlgItem(log, 920), "the prayer log opens at today's prayers");
    click(log, 920);
    SYSTEMTIME now{}; GetLocalTime(&now);
    auto today = civil::iso({now.wYear, now.wMonth, now.wDay});
    expect(readTextFile(directory + L"\\prayer-log.txt").find(today + L" 10000") != std::wstring::npos, "Fajr is marked for today");
    click(log, 921); checkFit(log, "prayer log"); snapshot(n.notch, L"prayer-log"); click(log, 921);
    PostMessageW(log, WM_KEYDOWN, VK_NEXT, 0); pump(n.app, 50); click(log, 934); checkFit(log, "prayer log, earlier days"); snapshot(n.notch, L"prayer-log-earlier");
    expect(readTextFile(directory + L"\\prayer-log.txt").find(L" 00001") != std::wstring::npos, "yesterday's Isha is marked"); click(log, 934);
    click(log, 940); expect(IsWindowEnabled(GetDlgItem(log, 941)) != FALSE, "and any of the thirty days before");
    PostMessageW(log, WM_KEYDOWN, VK_PRIOR, 0); pump(n.app, 50);
    click(log, 920);
    expect(readTextFile(directory + L"\\prayer-log.txt").find(today) == std::wstring::npos, "and unmarked");
    n.back();
    HWND times = n.open(L"Prayer times", L"Perch.PrayerTimes");
    checkFit(times, "prayer times"); snapshot(n.notch, L"prayer-times");
    int next = 0;
    for (HWND c = GetWindow(times, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) if (IsWindowVisible(c) && windowText(c).find(L", next prayer") != std::wstring::npos) ++next;
    expect(next == 1 && hasText(times, L"Cairo"), "today's times, with the next one marked");
    PostMessageW(times, WM_KEYDOWN, VK_NEXT, 0); pump(n.app, 50); checkFit(times, "prayer times, choices"); snapshot(n.notch, L"prayer-choices");
    choose(times, 1003, prayer::Karachi); choose(times, 1004, 1);
    auto saved = prayer::loadPreference(directory + L"\\prayer.ini");
    expect(saved.method == prayer::Karachi && saved.hanafi && saved.city.id, "the method and the time of Asr are saved");
    choose(times, 1003, 0); choose(times, 1004, 0);
    PostMessageW(times, WM_KEYDOWN, VK_NEXT, 0); pump(n.app, 50); checkFit(times, "prayer times, about"); snapshot(n.notch, L"prayer-about");
    PostMessageW(times, WM_KEYDOWN, VK_PRIOR, 0); PostMessageW(times, WM_KEYDOWN, VK_PRIOR, 0); pump(n.app, 50);
    click(times, 1008); SetDlgItemTextW(times, 1001, L"alex"); pump(n.app, 50);
    expect(windowText(GetDlgItem(times, 1100)).find(L"Alexandria") == 0, "a city is found as you type"); checkFit(times, "prayer city"); snapshot(n.notch, L"prayer-city");
    click(times, 1100); pump(n.app, 50); expect(hasText(times, L"Alexandria"), "and one click shows its times");
    click(times, 1008); SetDlgItemTextW(times, 1001, L"zzzz"); pump(n.app, 50); checkFit(times, "no such city"); snapshot(n.notch, L"prayer-city-none");
    SetDlgItemTextW(times, 1001, L"Cairo"); pump(n.app, 50); click(times, 1100); pump(n.app, 50);
    expect(prayer::loadPreference(directory + L"\\prayer.ini").city.name.find(L"Cairo") == 0, "the city is saved");
    n.back();
    auto before = prayer::loadPreference(directory + L"\\prayer.ini").ramadan;
    n.open(L"Suhoor and iftar times", nullptr);
    expect(prayer::loadPreference(directory + L"\\prayer.ini").ramadan != before, "Ramadan times turn on and off in one step");
    n.open(L"Suhoor and iftar times", nullptr);
    expect(prayer::loadPreference(directory + L"\\prayer.ini").ramadan == before, "and back");
    n.close();
}
void timerTools(Notch& n, const std::wstring& directory) {
    HWND timers = n.open(L"Timers", L"Perch.Timers");
    checkFit(timers, "timers, none running");
    snapshot(n.notch, L"timers-none");
    SetDlgItemTextW(timers, 1001, L"soon");
    click(timers, 1003);
    expect(extra(directory, L"Timers").empty() && windowText(n.notch).find(L"Type minutes such as") == 0, "a duration that cannot be read starts nothing");
    SetDlgItemTextW(timers, 1001, L"Tea 0:02");
    click(timers, 1003);
    expect(settle(n.app, [&] { return extra(directory, L"Timers").find(L"Tea|") != std::wstring::npos && IsWindowVisible(GetDlgItem(timers, 1030)) != FALSE; }), "a timer starts and is saved");
    click(timers, 1010); pump(n.app, 50); // 5 min
    checkFit(timers, "timers, two running");
    snapshot(n.notch, L"timers");
    click(timers, 1031);
    expect(windowText(GetDlgItem(timers, 1031)) == L"Resume 5 min" && extra(directory, L"Timers").find(L" 1 5 min|") != std::wstring::npos, "the second timer pauses");
    PostMessageW(timers, WM_KEYDOWN, VK_NEXT, 0); pump(n.app, 50);
    expect(IsWindowVisible(GetDlgItem(timers, 1041)) != FALSE, "the next page has more choices"); checkFit(timers, "timers, more"); snapshot(n.notch, L"timers-more");
    click(timers, 1041);
    PostMessageW(timers, WM_KEYDOWN, VK_PRIOR, 0); pump(n.app, 50);
    expect(hasText(timers, L"5 min, 6:00, paused"), "and another minute");
    click(timers, 1051); pump(n.app, 50);
    expect(!IsWindowVisible(GetDlgItem(timers, 1031)), "Stop removes it");
    n.close();
    snapshot(n.notch, L"closed-timer");
    pump(n.app, 2000); // the timer ends two seconds after it started, and is checked each second
    HWND card = nullptr;
    settle(n.app, [&] { return (card = find(L"Perch.Card")) != nullptr; });
    snapshot(card, L"timer-card");
    expect(card != nullptr && windowText(card).find(L"Tea is done") != std::wstring::npos, "a card says when a timer ends, with the notch closed");
    expect(extra(directory, L"Timers").empty(), "and it is no longer saved");
    click(card, 2101); pump(n.app, 50); // Again
    expect(extra(directory, L"Timers").find(L"Tea|") != std::wstring::npos, "Again starts it once more");
    timers = n.open(L"Timers", L"Perch.Timers");
    click(timers, 1050); pump(n.app, 50);
    expect(extra(directory, L"Timers").empty(), "and it can be stopped");
    while (HWND left = find(L"Perch.Card")) click(left, 2100);

    n.back();
    HWND water = n.open(L"Water reminders", L"Perch.Water");
    press(water, 1060);
    expect(extra(directory, L"Water").find(L"1 60 ") == 0, "water reminders turn on, every hour");
    choose(water, 1061, 0);
    expect(extra(directory, L"Water").find(L"1 30 ") == 0, "every 30 minutes");
    click(water, 1065);
    expect(hasText(water, L"1 of 8 glasses today"), "a glass is counted"); checkFit(water, "water"); snapshot(n.notch, L"water");
    PostMessageW(water, WM_KEYDOWN, VK_NEXT, 0); pump(n.app, 50); choose(water, 1064, 6); checkFit(water, "water, goal"); snapshot(n.notch, L"water-goal");
    expect(extra(directory, L"Water").find(L" 10 1 ") != std::wstring::npos, "a goal of ten glasses");
    press(water, 1060);
    expect(extra(directory, L"Water").find(L"0 ") == 0, "and they turn off");
    n.back();
    HWND awake = n.open(L"Keep awake", L"Perch.Awake");
    expect(hasText(awake, L"Windows decides"), "nothing changes by opening it"); checkFit(awake, "awake"); snapshot(n.notch, L"awake");
    click(awake, 1071);
    expect(hasText(awake, L"Staying awake for 1:00:00") || hasText(awake, L"Staying awake for 59:5"), "keeping awake for an hour (a stand-in in tests)");
    click(awake, 1075);
    expect(hasText(awake, L"Staying awake until"), "or until it is turned off"); checkFit(awake, "awake, on"); snapshot(n.notch, L"awake-on");
    click(awake, 1079);
    expect(hasText(awake, L"Windows decides"), "and stops");
    n.back();
    n.open(L"Week number", nullptr);
    n.close();
}
void systemTools(Notch& n, const std::wstring& directory) {
    HWND system = n.open(L"System", L"Perch.System");
    pump(n.app, 1300); // a second reading, for the processor
    checkFit(system, "system");
    snapshot(n.notch, L"system");
    expect(hasText(system, L"Processor ") && hasText(system, L"Memory ") && hasText(system, L"Network "), "processor, memory and network are shown");
    pump(n.app, 2200); snapshot(n.notch, L"system-graphs");
    for (int i = 0; i < 9; ++i) { PostMessageW(system, WM_KEYDOWN, VK_NEXT, 0); pump(n.app, 30); }
    checkFit(system, "system, choices"); snapshot(n.notch, L"system-choices");
    press(system, 1122);
    expect(extra(directory, L"SystemInNotch") == L"1", "system use can show in the closed notch");
    press(system, 1122);
    expect(extra(directory, L"SystemInNotch") == L"0", "and stop");
    n.back();
    n.open(L"Battery", L"Perch.System");
    n.back();
    n.open(L"System use in the notch", nullptr);
    expect(extra(directory, L"SystemInNotch") == L"1", "turned on from the search");
    n.open(L"System use in the notch", nullptr);
    expect(extra(directory, L"SystemInNotch") == L"0", "and off");
    n.close();
}
void soundTools(Notch& n, const std::wstring& directory) {
    HWND sound = n.open(L"Sound", L"Perch.Sound");
    checkFit(sound, "sound");
    snapshot(n.notch, L"sound");
    expect(hasText(sound, L"Volume, 40%") && hasText(sound, L"Mute"), "the stand-in volume is shown");
    click(sound, 1204);
    expect(hasText(sound, L"Volume, muted") && hasText(sound, L"Unmute"), "Mute, with the stand-in");
    click(sound, 1204);
    click(sound, 1211);
    expect(windowText(n.notch).find(L"Sound now plays on Headphones (stand-in).") == 0 && windowText(GetDlgItem(sound, 1211)).find(L"Playing here") != std::wstring::npos, "another output");
    expect(hasText(sound, L"Stand-in recorder is using the microphone."), "who is using the microphone"); snapshot(n.notch, L"sound-headphones");
    PostMessageW(sound, WM_KEYDOWN, VK_NEXT, 0); pump(n.app, 50); checkFit(sound, "sound, choices"); snapshot(n.notch, L"sound-choices");
    press(sound, 1206);
    expect(extra(directory, L"VolumePeek") == L"0", "no volume in the notch");
    press(sound, 1206);
    expect(extra(directory, L"VolumePeek") == L"1", "and back");
    n.back();
    n.open(L"Mute microphone", nullptr);
    n.open(L"Mute microphone", nullptr);
    n.open(L"Mute sound", nullptr);
    n.open(L"Mute sound", nullptr);
    HWND output = n.open(L"Sound output", L"Perch.Sound");
    expect(GetFocus() == GetDlgItem(output, 1210), "Sound output opens at the list of outputs");
    n.close();
    pump(n.app, 2200);
    snapshot(n.notch, L"closed-privacy"); // the amber dot of the stand-in recorder
}
void quickTools(Notch& n) {
    HWND quick = n.open(L"Brightness", L"Perch.Quick");
    pump(n.app, 300); // the worker's answer
    checkFit(quick, "brightness");
    snapshot(n.notch, L"brightness");
    expect(hasText(quick, L"Built-in display (stand-in)") && hasText(quick, L"Monitor (stand-in)"), "both stand-in screens are listed");
    HWND monitor = GetDlgItem(quick, 1302);
    SendMessageW(monitor, TBM_SETPOS, TRUE, 30);
    SendMessageW(quick, WM_HSCROLL, MAKEWPARAM(TB_THUMBPOSITION, 30), reinterpret_cast<LPARAM>(monitor));
    expect(hasText(quick, L"Monitor (stand-in), 30%"), "the monitor's level follows its slider");
    n.back();
    HWND wireless = n.open(L"Wireless", L"Perch.Wireless");
    pump(n.app, 300); checkFit(wireless, "wireless"); snapshot(n.notch, L"wireless");
    click(wireless, 1320); pump(n.app, 300);
    expect(windowText(GetDlgItem(wireless, 1320)) == L"Wi-Fi, off", "Wi-Fi turns off, with the stand-in");
    click(wireless, 1320); pump(n.app, 300);
    expect(windowText(GetDlgItem(wireless, 1320)) == L"Wi-Fi, on, Connected to Stand-in network, signal 80%", "and on again, connected");
    click(wireless, 1321); pump(n.app, 300);
    expect(windowText(GetDlgItem(wireless, 1321)) == L"Bluetooth, on", "Bluetooth turns on"); snapshot(n.notch, L"wireless-on");
    PostMessageW(wireless, WM_KEYDOWN, VK_NEXT, 0); pump(n.app, 50); checkFit(wireless, "wireless, more"); snapshot(n.notch, L"wireless-more");
    n.back();
    n.open(L"Bluetooth", nullptr);
    pump(n.app, 300);
    wireless = n.open(L"Wireless", L"Perch.Wireless"); pump(n.app, 300);
    expect(windowText(GetDlgItem(wireless, 1321)) == L"Bluetooth, off", "and off from the feature list");
    n.back();
    quick = n.open(L"Brightness", L"Perch.Quick");
    pump(n.app, 300);
    expect(SendMessageW(GetDlgItem(quick, 1302), TBM_GETPOS, 0, 0) == 30, "the monitor kept its new brightness");
    n.back();
    n.open(L"Dimmer screen", nullptr);
    pump(n.app, 300);
    quick = n.open(L"Brightness", L"Perch.Quick");
    pump(n.app, 300);
    expect(SendMessageW(GetDlgItem(quick, 1301), TBM_GETPOS, 0, 0) == 60, "Dimmer screen takes the built-in display from 70% to 60%");
    n.close();
}
// The hidden window that hears about copies, of this test only.
HWND companionWindow() {
    for (HWND w = FindWindowExW(nullptr, nullptr, L"Perch.Companion", nullptr); w; w = FindWindowExW(nullptr, w, L"Perch.Companion", nullptr))
        if (GetWindowThreadProcessId(w, nullptr) == GetCurrentThreadId()) return w;
    return nullptr;
}
void clipboardTools(Notch& n, const std::wstring& directory) {
    HWND clip = n.open(L"Clipboard history", L"Perch.Clipboard");
    checkFit(clip, "clipboard history, off"); snapshot(n.notch, L"clipboard-off");
    expect(hasText(clip, L"Turn this on"), "it keeps nothing until turned on");
    HWND copies = companionWindow();
    expect(copies != nullptr, "the companion window is there");
    SendMessageW(copies, WM_CLIPBOARDUPDATE, 0, 0);
    expect(hasText(clip, L"Turn this on"), "a copy while it is off is not kept");
    press(clip, 1401);
    expect(extra(directory, L"ClipboardHistory") == L"1", "turned on and remembered");
    for (int i = 0; i < 4; ++i) SendMessageW(copies, WM_CLIPBOARDUPDATE, 0, 0); // one, two, a private one, one again
    pump(n.app, 50);
    expect(windowText(GetDlgItem(clip, 1410)).find(L"Stand-in copy one, Just now") == 0, "the newest copy is first");
    expect(windowText(GetDlgItem(clip, 1411)).find(L"Stand-in copy two, over two lines") == 0, "on one line");
    expect(!IsWindowVisible(GetDlgItem(clip, 1412)), "private text and repeats are not added");
    checkFit(clip, "clipboard history");
    snapshot(n.notch, L"clipboard");
    click(clip, 1411);
    expect(windowText(GetDlgItem(clip, 1410)).find(L"Stand-in copy two") == 0 && windowText(n.notch).find(L"Copied.") == 0, "copying an entry again brings it to the top");
    click(clip, 1431);
    expect(windowText(GetDlgItem(clip, 1431)) == L"Unpin", "pinned");
    snapshot(n.notch, L"clipboard-pinned");
    PostMessageW(clip, WM_KEYDOWN, VK_NEXT, 0); pump(n.app, 50); checkFit(clip, "clipboard history, more"); snapshot(n.notch, L"clipboard-more");
    click(clip, 1404); SetWindowTextW(GetDlgItem(clip, 1402), L"TWO lines");
    expect(IsWindowVisible(GetDlgItem(clip, 1410)) && !IsWindowVisible(GetDlgItem(clip, 1411)), "search narrows the list"); checkFit(clip, "clipboard search"); snapshot(n.notch, L"clipboard-search");
    SetWindowTextW(GetDlgItem(clip, 1402), L"nothing like it"); expect(hasText(clip, L"No copied text matches"), "and says when nothing matches");
    click(clip, 1405);
    click(clip, 1403);
    expect(windowText(GetDlgItem(clip, 1410)).find(L"Stand-in copy one") == 0 && !IsWindowVisible(GetDlgItem(clip, 1411)), "clearing keeps pinned text");
    press(clip, 1401);
    expect(extra(directory, L"ClipboardHistory") == L"0" && hasText(clip, L"Turn this on"), "turning it off forgets everything");
    n.close();
}
// The card that mentions text, among any others still showing.
HWND cardWith(const std::wstring& text) {
    for (HWND w = FindWindowExW(nullptr, nullptr, L"Perch.Card", nullptr); w; w = FindWindowExW(nullptr, w, L"Perch.Card", nullptr))
        if (GetWindowThreadProcessId(w, nullptr) == GetCurrentThreadId() && IsWindowVisible(w) && windowText(w).find(text) != std::wstring::npos) return w;
    return nullptr;
}
void downloadTools(Notch& n, const std::wstring& directory) {
    auto folder = directory + L"\\Downloads";
    CreateDirectoryW(folder.c_str(), nullptr);
    n.open(L"Download notices", nullptr);
    expect(extra(directory, L"DownloadNotices") == L"1", "download notices turn on");
    writeTextFile(folder + L"\\report.pdf", L"stand-in download");
    pump(n.app, 2500); // checked each second; a new file waits two seconds to settle, so up to four
    HWND card = nullptr;
    settle(n.app, [&] { return (card = cardWith(L"report.pdf")) != nullptr; });
    snapshot(card, L"download-card");
    expect(card != nullptr, "a card says when a download finishes");
    click(card, 2102); pump(n.app, 320); // Keep on shelf
    expect(readTextFile(directory + L"\\shelf.txt").find(L"report.pdf") != std::wstring::npos, "and puts it on the file shelf");
    // The shelf, with that file and those kept before.
    HWND shelf = n.open(L"File shelf", L"Perch.Shelf");
    expect(windowText(GetDlgItem(shelf, 1010)) == L"report.pdf, PDF, chosen" && IsWindowEnabled(GetDlgItem(shelf, 1007)), "the first file is chosen"); checkFit(shelf, "shelf"); snapshot(n.notch, L"shelf");
    click(shelf, 1012);
    expect(windowText(GetDlgItem(shelf, 1010)) == L"report.pdf, PDF" && windowText(GetDlgItem(shelf, 1012)) == L"Budget 2026.xlsx, Spreadsheet, chosen", "a click chooses one file");
    SetFocus(GetDlgItem(shelf, 1012)); PostMessageW(GetFocus(), WM_KEYDOWN, VK_RIGHT, 0); PostMessageW(GetFocus(), WM_KEYDOWN, VK_RIGHT, 0); pump(n.app, 50);
    expect(windowText(GetDlgItem(shelf, 1010)) == L"Contract draft final version.pdf, PDF, chosen" && GetFocus() == GetDlgItem(shelf, 1010) && !IsWindowVisible(GetDlgItem(shelf, 1012)), "the arrow keys go on to the next files"); checkFit(shelf, "shelf, next files"); snapshot(n.notch, L"shelf-next");
    PostMessageW(shelf, WM_KEYDOWN, VK_NEXT, 0); pump(n.app, 50); checkFit(shelf, "shelf, more"); snapshot(n.notch, L"shelf-more");
    click(shelf, 1004); expect(readTextFile(directory + L"\\shelf.txt").find(L"Contract") == std::wstring::npos && GetFileAttributesW((directory + L"\\Shelf\\Contract draft final version.pdf").c_str()) != INVALID_FILE_ATTRIBUTES, "Remove takes it off the shelf and leaves the file");
    click(shelf, 1005); expect(readTextFile(directory + L"\\shelf.txt").empty() && hasText(shelf, L"Nothing on the shelf yet"), "Clear empties the shelf"); checkFit(shelf, "shelf, empty"); snapshot(n.notch, L"shelf-empty");
    n.back();
    n.open(L"Download notices", nullptr);
    expect(extra(directory, L"DownloadNotices") == L"0", "and off");
    n.close();
    DeleteFileW((folder + L"\\report.pdf").c_str());
    RemoveDirectoryW(folder.c_str());
}
// Snipping opens Windows' own tool, so here each entry only says what it would do.
void captureTools(Notch& n) {
    n.open(L"Screenshot", nullptr);
    n.open(L"Copy text from the screen", nullptr);
    n.open(L"Copy text from a copied picture", nullptr);
    expect(IsWindowVisible(n.notch) != FALSE, "the capture entries run without opening anything");
    n.close();
}
}
void weatherTools(Notch& n, const std::wstring& directory) {
    HWND weather = n.open(L"Weather", L"Perch.Weather");
    checkFit(weather, "weather, off"); snapshot(n.notch, L"weather-off");
    expect(hasText(weather, L"Weather for your prayer city. When on, Perch sends the location"), "the weather is off until turned on, and says what it sends");
    expect(!IsWindowVisible(GetDlgItem(weather, 1504)), "and shows none");
    click(weather, 1505);
    expect(extra(directory, L"Weather") == L"1", "turned on and remembered");
    expect(settle(n.app, [&] { return hasText(weather, L"21\u00B0, Partly cloudy in Cairo"); }), "the weather now for the prayer city, from the stand-in answer");
    expect(hasText(weather, L"Today, Partly cloudy") || hasText(weather, L"Wednesday, Light rain") || hasText(weather, L"Tomorrow, Light rain") || hasText(weather, L"Today, Light rain"), "and the days after it");
    click(weather, 1502);
    expect(hasText(weather, L"71\u00B0, Partly cloudy") && extra(directory, L"WeatherFahrenheit") == L"1", "in Fahrenheit when asked");
    click(weather, 1502);
    checkFit(weather, "weather");
    snapshot(n.notch, L"weather");
    PostMessageW(weather, WM_KEYDOWN, VK_NEXT, 0); pump(n.app, 50); checkFit(weather, "weather, choices"); snapshot(n.notch, L"weather-choices");
    press(weather, 1503);
    expect(extra(directory, L"WeatherInNotch") == L"1", "the temperature can show in the closed notch");
    n.back();
    n.open(L"Weather in the notch", nullptr);
    expect(extra(directory, L"WeatherInNotch") == L"0", "and that turns off from the list");
    n.open(L"Weather in the notch", nullptr);
    expect(extra(directory, L"WeatherInNotch") == L"1", "and on again");
    n.close(); pump(n.app, 1300);
    snapshot(n.notch, L"closed-weather");
    weather = n.open(L"Weather", L"Perch.Weather");
    press(weather, 1501);
    expect(extra(directory, L"Weather") == L"0" && !IsWindowVisible(GetDlgItem(weather, 1504)), "turned off, the forecast is gone");
    n.close();
}
void lyricsTools(Notch& n, const std::wstring& directory) {
    HWND lyrics = n.open(L"Lyrics", L"Perch.Lyrics");
    checkFit(lyrics, "lyrics, off"); snapshot(n.notch, L"lyrics-off");
    expect(hasText(lyrics, L"Lyrics for the music that plays. When on, Perch sends the title, singer, album and length"), "lyrics are off until turned on, and it says what is sent");
    click(lyrics, 1603);
    expect(extra(directory, L"Lyrics") == L"1", "turned on and remembered");
    pump(n.app, 1600);
    expect(hasText(lyrics, L"Stand-in song, Stand-in singer, 00:0"), "the song that plays, and how far it is");
    expect(hasText(lyrics, L"Stand-in line one"), "timed lyrics, at the line being sung");
    checkFit(lyrics, "lyrics");
    snapshot(n.notch, L"lyrics");
    pump(n.app, 1400);
    expect(hasText(lyrics, L"Stand-in line two"), "the lyrics follow the song");
    snapshot(n.notch, L"lyrics-second");
    PostMessageW(lyrics, WM_KEYDOWN, VK_NEXT, 0); pump(n.app, 50); checkFit(lyrics, "lyrics, choices"); snapshot(n.notch, L"lyrics-choices");
    n.close(); pump(n.app, 1200);
    snapshot(n.notch, L"closed-lyrics");
    lyrics = n.open(L"Lyrics", L"Perch.Lyrics");
    press(lyrics, 1602);
    expect(extra(directory, L"LyricsInNotch") == L"0", "the closed notch can show the title instead");
    press(lyrics, 1602);
    press(lyrics, 1601);
    expect(extra(directory, L"Lyrics") == L"0" && !hasText(lyrics, L"Stand-in line"), "turned off, the lyrics are gone");
    n.close();
}
int closedWidth(HWND notch) { RECT box{}; return GetWindowRgnBox(notch, &box) == ERROR ? 0 : box.right - box.left; }
// The closed notch's width once it has stopped changing: it looks again each second and then moves to its new size.
int steadyWidth(Notch& n) {
    int last = -1, now = closedWidth(n.notch);
    for (int tries = 0; tries < 6 && now != last; ++tries) { pump(n.app, 1100); last = now; now = closedWidth(n.notch); }
    return now;
}
void birdTools(Notch& n, const std::wstring& directory) {
    int before = steadyWidth(n); // the stand-in song of the lyrics check stops with it
    HWND bird = n.open(L"Perch bird", L"Perch.Bird");
    checkFit(bird, "bird, off");
    expect(hasText(bird, L"Perch's bird sits at the left of the closed notch"), "it says what the bird is, and that it never says anything alone");
    expect(!IsWindowEnabled(GetDlgItem(bird, 1702)), "sleeping is an option of the bird");
    press(bird, 1701);
    expect(extra(directory, L"Bird") == L"1" && IsWindowEnabled(GetDlgItem(bird, 1702)), "turned on and remembered");
    checkFit(bird, "bird");
    pump(n.app, 100); // so the picture shows the box ticked
    snapshot(n.notch, L"bird");
    PostMessageW(bird, WM_KEYDOWN, VK_NEXT, 0); pump(n.app, 50); checkFit(bird, "bird, moods"); snapshot(n.notch, L"bird-moods");
    n.close();
    expect(before > 0 && steadyWidth(n) == before, "with nothing else going on, the bird takes the place of Perch's mark");
    snapshot(n.notch, L"closed-bird");
    n.open(L"Next prayer in the notch", nullptr); n.close();
    int with = steadyWidth(n);
    snapshot(n.notch, L"closed-bird-prayer");
    n.open(L"Bird on the notch", nullptr);
    expect(extra(directory, L"Bird") == L"0", "and it flies off from the list in one step");
    n.close();
    expect(with > steadyWidth(n), "beside something else, the closed notch makes room for the bird, and takes it back"); // a minute may pass, never the bird's width
    n.open(L"Next prayer in the notch", nullptr); n.close(); pump(n.app, 1200);
}
HWND dockWindow() {
    for (HWND w = FindWindowExW(nullptr, nullptr, L"Perch.Dock", nullptr); w; w = FindWindowExW(nullptr, w, L"Perch.Dock", nullptr))
        if (GetWindowThreadProcessId(w, nullptr) == GetCurrentThreadId()) return w;
    return nullptr;
}
void dockTools(Notch& n, const std::wstring& directory) {
    HWND settings = n.open(L"Dock", L"Perch.DockSettings");
    checkFit(settings, "dock, off");
    expect(!dockWindow() && !IsWindowEnabled(GetDlgItem(settings, 1812)), "no dock until it is turned on, and the taskbar only hides with it");
    press(settings, 1811);
    pump(n.app, 700);
    HWND dock = dockWindow();
    expect(dock && IsWindowVisible(dock) && extra(directory, L"Dock") == L"1", "the dock shows, and that is remembered");
    expect(windowText(dock) == L"Dock: Stand-in notes, Stand-in browser (2 windows)", "each program once, without helper windows and dialogs");
    RECT place{}; GetWindowRect(dock, &place);
    MONITORINFO screen{}; screen.cbSize = sizeof(screen); GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &screen);
    long middle = (place.left + place.right) / 2 - (screen.rcWork.left + screen.rcWork.right) / 2;
    expect(place.bottom <= screen.rcWork.bottom && place.bottom >= screen.rcWork.bottom - 40 && middle >= -2 && middle <= 2, "at the bottom of the screen, in the middle");
    snapshot(dock, L"dock");
    checkFit(settings, "dock");
    { // the bird can sit on the dock instead of the notch, and goes back with one switch
        HWND bird = n.open(L"Perch bird", L"Perch.Bird");
        expect(!IsWindowEnabled(GetDlgItem(bird, 1703)), "the dock is a place for a bird that is on");
        press(bird, 1701); press(bird, 1703); pump(n.app, 300);
        expect(extra(directory, L"Bird") == L"1" && extra(directory, L"BirdOnDock") == L"1" && IsWindowVisible(dock), "the bird moves to the dock, and that is remembered");
        checkFit(bird, "bird, on the dock");
        snapshot(dock, L"dock-bird");
        press(bird, 1703); press(bird, 1701); pump(n.app, 100);
        expect(extra(directory, L"BirdOnDock") == L"0" && extra(directory, L"Bird") == L"0", "and back to the notch, then off");
        n.close();
    }
    // The glass theme, from General settings, reaches the notch and the dock together.
    auto general = [&](const wchar_t* key) { wchar_t v[16]{}; GetPrivateProfileStringW(L"Perch", key, L"", v, 16, (directory + L"\\settings.ini").c_str()); return std::wstring(v); };
    auto clearGlass = [&] { COLORREF key = 0; BYTE alpha = 0; DWORD flags = 0; GetLayeredWindowAttributes(n.notch, &key, &alpha, &flags); return (flags & LWA_COLORKEY) != 0; };
    std::wstring before = general(L"Theme");
    expect(!clearGlass(), "a solid notch lets nothing through");
    n.open(L"Glass theme", nullptr); pump(n.app, 300);
    ui::Palette look; look.update();
    expect(general(L"Theme") == L"3" && IsWindowVisible(dock), "the glass theme is remembered, and the dock stays");
    expect(look.glass == clearGlass() && (!look.glass || look.dark), "the notch is clear glass where Windows can blur, with light text, and dark where it cannot");
    snapshot(dock, L"dock-glass");
    settings = n.open(L"Dock", L"Perch.DockSettings");
    checkFit(settings, "dock, glass");
    n.open(before == L"1" ? L"Light theme" : before == L"0" ? L"Match Windows theme" : L"Dark theme", nullptr); pump(n.app, 300);
    expect(general(L"Theme") == (before.empty() ? L"2" : before) && !clearGlass(), "and the solid theme comes back");
    settings = n.open(L"Dock", L"Perch.DockSettings");
    press(settings, 1812);
    expect(extra(directory, L"DockTaskbar") == L"1" && extra(directory, L"TaskbarRestore") == L"3" && windowText(n.notch).find(L"The taskbar is hidden.") == 0, "the taskbar hides, and what to put back is kept");
    pump(n.app, 100); // so the picture shows the box ticked
    snapshot(n.notch, L"dock-settings");
    n.open(L"Hide the taskbar", nullptr);
    expect(extra(directory, L"DockTaskbar") == L"0" && extra(directory, L"TaskbarRestore") == L"0", "the taskbar comes back from the list in one step");
    n.open(L"Hide the taskbar", nullptr);
    expect(extra(directory, L"TaskbarRestore") == L"3", "and hides again");
    n.open(L"Show the dock", nullptr);
    expect(!IsWindowVisible(dock) && extra(directory, L"Dock") == L"0" && extra(directory, L"TaskbarRestore") == L"0", "turning the dock off brings the taskbar back");
    n.close();
}
// PERCH_TOOLS names the tools to test, such as "timers,weather", while working on them. Without it, all of them.
bool wanted(const wchar_t* name) {
    wchar_t names[200]{}; if (!GetEnvironmentVariableW(L"PERCH_TOOLS", names, 200)) return true;
    return (L"," + std::wstring(names) + L",").find(L"," + std::wstring(name) + L",") != std::wstring::npos;
}
int main() {
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_STANDARD_CLASSES}; InitCommonControlsEx(&controls);
    Gdiplus::GdiplusStartupInput input; ULONG_PTR token = 0; Gdiplus::GdiplusStartup(&token, &input, nullptr);
    wchar_t temporary[MAX_PATH]{}; GetTempPathW(MAX_PATH, temporary);
    auto directory = std::wstring(temporary) + L"Perch.CompanionTests." + number(GetCurrentProcessId());
    int result = 0;
    try {
        ensureDirectory(directory);
        SetEnvironmentVariableW(L"PERCH_STANDIN_MICROPHONE", L"1"); // the stand-in recorder, for the privacy dot
        SetEnvironmentVariableW(L"PERCH_STANDIN_SONG", L"1");       // a stand-in song, while lyrics are on
        auto matches = prayer::findCities(L"Cairo"); expect(!matches.empty(), "test city exists");
        prayer::Preference preference; preference.city = matches.front(); preference.kahf = false;
        prayer::savePreference(directory + L"\\prayer.ini", preference);
        // Keep every prayer acknowledged: these tests must not play the Adhan.
        for (int i = 0; i < prayer::Count; ++i) prayer::savePrayerDelivery(directory + L"\\prayer.ini", i, currentTime() + 3 * 86400);
        // Files kept on the shelf earlier.
        auto shelf = directory + L"\\Shelf"; std::wstring kept = shelf + L"\n";
        const wchar_t* shelfFiles[] = {L"Budget 2026.xlsx", L"Site photo 14.jpg", L"Contract draft final version.pdf", L"Notes.txt"};
        ensureDirectory(shelf);
        for (auto name : shelfFiles) { writeTextFile(shelf + L"\\" + name, L"stand-in"); kept += shelf + L"\\" + name + L"\n"; }
        writeTextFile(directory + L"\\shelf.txt", kept);
        {
            SqliteRepository repository(directory + L"\\tasks.db");
            MainWindow application(repository, directory);
            HWND window = application.create(GetModuleHandleW(nullptr), true);
            expect(IsWindow(window) != FALSE, "Perch starts");
            pump(application, 50);
            Notch n{application, find(L"Perch.Notch")};
            expect(n.notch != nullptr, "the notch is there");
            if (wanted(L"prayer")) prayerTools(n, directory);
            if (wanted(L"timers")) timerTools(n, directory);
            if (wanted(L"system")) systemTools(n, directory);
            if (wanted(L"sound")) soundTools(n, directory);
            if (wanted(L"quick")) quickTools(n);
            if (wanted(L"clipboard")) clipboardTools(n, directory);
            if (wanted(L"downloads")) downloadTools(n, directory);
            if (wanted(L"capture")) captureTools(n);
            if (wanted(L"weather")) weatherTools(n, directory);
            if (wanted(L"lyrics")) lyricsTools(n, directory);
            if (wanted(L"bird")) birdTools(n, directory);
            if (wanted(L"dock")) dockTools(n, directory);
            expect(!IsWindowVisible(window), "no other window is ever shown");
            // With every tool opened and kept, Perch with these tests must stay within its 50 MB budget.
            PROCESS_MEMORY_COUNTERS memory{}; memory.cb = sizeof(memory);
            expect(GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory)) && memory.PeakWorkingSetSize < 50000000, "every tool opened, the working set stays under 50 MB");
            std::cout << "Peak working set with every tool opened: " << memory.PeakWorkingSetSize / 100000 / 10.0 << " MB (limit 50 MB).\n";
            DestroyWindow(window); pump(application, 50);
        }
        std::cout << "PASS: " << checks << " companion checks in the real notch (tasbih, prayer log, Ramadan, timers, water, keeping awake, system, sound, brightness, wireless, clipboard, downloads, capture, weather, lyrics, bird, dock).\n";
    } catch (const std::exception& error) { std::cerr << "FAIL after " << checks << ": " << error.what() << '\n'; result = 1; }
    for (auto name : {L"prayer.ini", L"settings.ini", L"prayer-log.txt", L"shelf.txt", L"tasks.db", L"tasks.db-journal", L"tasks.db-wal", L"tasks.db-shm"}) DeleteFileW((directory + L"\\" + name).c_str());
    for (auto name : {L"Budget 2026.xlsx", L"Site photo 14.jpg", L"Contract draft final version.pdf", L"Notes.txt"}) DeleteFileW((directory + L"\\Shelf\\" + name).c_str());
    RemoveDirectoryW((directory + L"\\Shelf").c_str());
    RemoveDirectoryW(directory.c_str());
    Gdiplus::GdiplusShutdown(token); return result;
}
