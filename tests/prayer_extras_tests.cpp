#include "../src/platform/prayer_location.h"
#include "../src/domain/prayer_log.h"
#include "../src/domain/tasbih.h"
#include "../src/application/notch_presenter.h"
#include <iostream>

using namespace dayapp;
using namespace dayapp::prayer;
using civil::gregorianDay;
namespace {
int checks = 0;
void expect(bool condition, const char* message) { ++checks; if (!condition) throw std::runtime_error(message); }
std::int64_t midnight(int day) { return static_cast<std::int64_t>(day - gregorianDay({1970, 1, 1})) * 86400; }
// Local minutes after midnight, for comparing with published timetables.
int local(std::int64_t utc, int day, int offset) { return static_cast<int>((utc - midnight(day)) / 60) + offset; }
void matches(const char* place, Settings settings, civil::Date date, int offset, const int (&reference)[Count]) {
    int day = gregorianDay(date);
    auto times = calculate(day, offset, settings);
    expect(times.available, place);
    for (int i = 0; i < Count; ++i) {
        int minutes = local(times.utc[i], day, offset);
        if (std::abs(minutes - reference[i]) > 1) {
            std::string message = std::string(place) + ": prayer " + std::to_string(i) + " is " + std::to_string(minutes / 60) + ":" +
                std::to_string(minutes % 60) + ", the timetable says " + std::to_string(reference[i] / 60) + ":" + std::to_string(reference[i] % 60);
            expect(false, message.c_str());
        }
        ++checks;
    }
}
void methods() {
    // Diyanet's own timetable for Istanbul (namazvakitleri.diyanet.gov.tr), 22 December 2026.
    matches("Istanbul, Diyanet", {41.01384, 28.94966, Diyanet, false}, {2026, 12, 22}, 180, {6 * 60 + 47, 13 * 60 + 7, 15 * 60 + 26, 17 * 60 + 46, 19 * 60 + 13});
    // The Aladhan timings service for 12 December 2026, with each method's published angles.
    matches("Kuwait City", {29.36972, 47.97833, Kuwait, false}, {2026, 12, 12}, 180, {5 * 60 + 8, 11 * 60 + 42, 14 * 60 + 32, 16 * 60 + 51, 18 * 60 + 13});
    matches("Doha", {25.28545, 51.53096, Qatar, false}, {2026, 12, 12}, 180, {4 * 60 + 48, 11 * 60 + 28, 14 * 60 + 26, 16 * 60 + 45, 18 * 60 + 15});
    matches("Tehran", {35.69439, 51.42151, Tehran, false}, {2026, 12, 12}, 210, {5 * 60 + 35, 11 * 60 + 58, 14 * 60 + 34, 17 * 60 + 12, 18 * 60 + 2});
    int day = gregorianDay({2026, 12, 12});
    auto doha = calculate(day, 180, {25.28545, 51.53096, Qatar, false});
    expect(doha.utc[Isha] - doha.utc[Maghrib] == 90 * 60, "Qatar: Isha 90 minutes after Maghrib, all year");
    auto tehran = calculate(day, 210, {35.69439, 51.42151, Tehran, false});
    auto league = calculate(day, 210, {35.69439, 51.42151, WorldLeague, false});
    expect(tehran.utc[Maghrib] - league.utc[Maghrib] >= 15 * 60, "Tehran: Maghrib waits for the redness to pass");
    expect(methodFor("TR") == Diyanet && methodFor("KW") == Kuwait && methodFor("QA") == Qatar && methodFor("IR") == Tehran, "Automatic picks the national method");
    expect(methodFor("EG") == Egyptian && methodFor("FR") == WorldLeague, "Other countries keep theirs");
    int june = gregorianDay({2026, 6, 21});
    auto north = calculate(june, 180, {59.33, 18.07, Tehran, false});
    expect(north.available && north.adjusted, "A Maghrib angle the sun never reaches follows the high-latitude rule");
    expect(north.utc[Maghrib] < north.utc[Isha], "and stays before Isha");
}
void ramadan() {
    int first = gregorianDay({2026, 2, 18}); // 1 Ramadan 1447 in the Umm al-Qura calendar
    expect(!fastingDay(first - 1) && fastingDay(first), "Ramadan begins on its first day");
    expect(!fastingDay(first, -1) && fastingDay(first + 1, -1), "A local sighting can begin it a day later");
    expect(fastingDay(first - 1, 1), "or a day earlier");
    int last = first; while (fastingDay(last + 1)) ++last;
    expect(last - first == 28 || last - first == 29, "and it lasts 29 or 30 days");
    expect(!fastingDay(first, 3), "Adjustments are limited");
    Settings makkah{21.427, 39.826, UmmAlQura, false};
    auto times = schedule(first, 180, makkah);
    auto fajr = times.today.utc[Fajr], maghrib = times.today.utc[Maghrib];
    auto before = nextFastingMoment(times, first, fajr - 60);
    expect(before && !before.iftar && before.utc == fajr, "Before Fajr: suhoor ends at Fajr");
    auto day = nextFastingMoment(times, first, fajr);
    expect(day && day.iftar && day.utc == maghrib, "From Fajr: the iftar at Maghrib");
    auto night = nextFastingMoment(times, first, maghrib);
    expect(night && !night.iftar && night.utc == times.tomorrow.utc[Fajr], "After the iftar: tomorrow's suhoor");
    auto eve = schedule(first - 1, 180, makkah);
    auto start = nextFastingMoment(eve, first - 1, eve.today.utc[Isha]);
    expect(start && !start.iftar && start.utc == eve.tomorrow.utc[Fajr], "The night before the first fast");
    auto earlier = schedule(first - 2, 180, makkah);
    expect(!nextFastingMoment(earlier, first - 2, earlier.today.utc[Isha]), "Nothing before Ramadan");
    auto end = schedule(last, 180, makkah);
    expect(!nextFastingMoment(end, last, end.today.utc[Maghrib]), "Nothing after the last iftar");
}
void log() {
    PrayerLog log; int today = gregorianDay({2026, 12, 22});
    expect(!log.prayed(today, Fajr) && log.count(today) == 0 && log.streak(today) == 0, "An empty log");
    log.set(today, Fajr, true); log.set(today, Maghrib, true);
    expect(log.prayed(today, Fajr) && !log.prayed(today, Dhuhr) && log.count(today) == 2, "Marked prayers");
    log.set(today, Fajr, false);
    expect(log.count(today) == 1, "and unmarked");
    for (int d = today - 3; d < today; ++d) for (int p = 0; p < Count; ++p) log.set(d, p, true);
    expect(log.streak(today) == 3, "An unfinished today keeps yesterday's streak");
    for (int p = 0; p < Count; ++p) log.set(today, p, true);
    expect(log.streak(today) == 4, "A complete today adds to it");
    log.set(today - 2, Asr, false);
    expect(log.streak(today) == 2, "A missed prayer breaks it");
    expect(log.prayed(today, 5) == false && log.prayed(today, -1) == false, "Out of range");
    log.set(today, 7, true);
    auto text = log.save();
    expect(text.find(L"2026-12-22 11111") != std::wstring::npos && text.find(L"2026-12-20 11011") != std::wstring::npos, "Saved one line a day");
    auto back = PrayerLog::load(L"\uFEFF" + text + L"garbage\r\n2026-13-01 11111\r\n2026-12-01 1x111\r\n");
    expect(back.save() == text, "Loads what it saved and skips what it does not understand");
    log.set(today - 1, Fajr, false); log.set(today - 1, Dhuhr, false); log.set(today - 1, Asr, false); log.set(today - 1, Maghrib, false); log.set(today - 1, Isha, false);
    expect(log.save().find(L"2026-12-21") == std::wstring::npos, "Empty days are not kept");
}
void tasbih() {
    int day = 100;
    Tasbih t;
    expect(t.phrase() == Tasbih::afterPrayer && t.current() == 0 && t.goal(33) == 33, "Starts with the after-prayer tasbih");
    for (int i = 0; i < 32; ++i) expect(t.press(day, 33) == Tasbih::Event::Counted, "counting");
    expect(t.press(day, 33) == Tasbih::Event::NextPhrase && t.current() == 1 && t.count() == 0, "33 SubhanAllah, then Alhamdulillah");
    t.undo(day, 33);
    expect(t.current() == 0 && t.count() == 32 && t.total(day) == 32, "Undo goes back across phrases");
    t.press(day, 33);
    for (int i = 0; i < 33; ++i) t.press(day, 99);
    expect(t.current() == 2 && t.goal(99) == 34, "then 34 Allahu Akbar, whatever target is chosen");
    for (int i = 0; i < 33; ++i) t.press(day, 33);
    expect(t.press(day, 33) == Tasbih::Event::Finished && t.reached(33) && t.rounds() == 1 && t.total(day) == 100, "100 in all");
    t.press(day, 33);
    expect(t.current() == 0 && t.count() == 1 && !t.reached(33), "Pressing again starts over");
    t.choose(3);
    expect(t.phrase() == 3 && t.count() == 0 && t.rounds() == 0, "Choosing another dhikr");
    for (int i = 0; i < 99; ++i) t.press(day, 100);
    expect(t.press(day, 100) == Tasbih::Event::Reached && t.reached(100), "reaches its target");
    t.undo(day, 100);
    expect(!t.reached(100) && t.rounds() == 0 && t.count() == 99, "Undo after the target");
    t.press(day, 100); t.press(day, 100);
    expect(t.count() == 1 && t.rounds() == 1, "A new round");
    t.choose(4); for (int i = 0; i < 2000; ++i) t.press(day, 0);
    expect(!t.reached(0) && t.count() == 2000, "No target counts on");
    expect(t.total(day + 1) == 0, "Today's total is for today");
    t.press(day + 1, 0);
    expect(t.total(day + 1) == 1, "and starts again tomorrow");
    auto saved = Tasbih::load(t.save(), 8);
    expect(saved.save() == t.save(), "The count survives a restart");
    expect(Tasbih::load(t.save(), 4).phrase() == Tasbih::afterPrayer, "A dhikr that is gone falls back");
    expect(Tasbih::load(L"nonsense", 8).count() == 0, "A damaged count starts fresh");
    auto list = builtInAdhkar();
    expect(list.size() == 8 && list[0].target == 33 && list[2].target == 34 && list[0].text == L"\u0633\u0628\u062D\u0627\u0646 \u0627\u0644\u0644\u0647", "Built-in adhkar");
    auto own = parseAdhkar(L"\uFEFF# a note\r\n\r\n  Hasbunallahu wa ni'mal wakil | 7 \r\nYa Hayyu ya Qayyum\r\n| 5\r\nTwo bars | x | 3\r\n" + std::wstring(500, L'a'));
    expect(own.size() == 4, "One dhikr a line, notes and empty lines skipped");
    expect(own[0].text == L"Hasbunallahu wa ni'mal wakil" && own[0].target == 7, "with its target");
    expect(own[1].target == 0, "or without one");
    expect(own[2].text == L"Two bars | x" && own[2].target == 3, "The last bar is the target");
    expect(own[3].text.size() == 400 && own[3].name.size() == 39, "Long adhkar are kept short in lists");
}
void preferences() {
    wchar_t path[MAX_PATH]{}, file[MAX_PATH]{};
    expect(GetTempPathW(MAX_PATH, path) && GetTempFileNameW(path, L"tdr", 0, file), "Temporary settings file");
    auto cairo = findCities(L"Cairo").at(0);
    Preference choice{cairo, Tehran, false};
    savePreference(file, choice);
    auto saved = loadPreference(file);
    expect(saved.method == Tehran && saved.ramadan && saved.hijriAdjustment == 0, "New methods are saved; Ramadan times default on");
    saved.ramadan = false; saved.hijriAdjustment = -1; savePreference(file, saved);
    saved = loadPreference(file);
    expect(!saved.ramadan && saved.hijriAdjustment == -1, "Ramadan choices survive a restart");
    WritePrivateProfileStringW(L"Prayer", L"HijriAdjustment", L"9", file);
    expect(loadPreference(file).hijriAdjustment == 0, "An impossible adjustment is ignored");
    expect(Preference{findCities(L"Istanbul").at(0)}.settings().method == Diyanet, "Istanbul uses Diyanet automatically");
    DeleteFileW(file);
}
void notch() {
    NotchSnapshot s; s.open = 3;
    NotchExtra quiet; quiet.id = 1; quiet.label = L"Sunny"; quiet.icon = 5;
    NotchExtra running; running.id = 2; running.level = ExtraLevel::Running; running.label = L"Tea"; running.value = L"03:00";
    NotchExtra urgent; urgent.id = 3; urgent.level = ExtraLevel::Urgent; urgent.label = L"Tea is ready"; urgent.tint = ExtraTint::Warning;
    s.extras = {quiet};
    auto view = presentNotch(s);
    expect(view.activity == NotchActivity::Extra && view.extra == 1 && view.label == L"Sunny" && view.icon == 5, "A quiet extra when nothing else happens");
    s.showPrayer = true; s.prayer = L"Next Asr 14:32";
    expect(presentNotch(s).activity == NotchActivity::Prayer, "but never over the next prayer");
    s.extras = {quiet, running};
    expect(presentNotch(s).extra == 2, "A running extra comes before the prayer");
    s.media = true; s.mediaPlaying = true;
    expect(presentNotch(s).extra == 2, "and before what is playing");
    s.stopwatch = true;
    expect(presentNotch(s).activity == NotchActivity::Stopwatch, "but after the stopwatch");
    s.extras = {quiet, running, urgent};
    view = presentNotch(s);
    expect(view.extra == 3 && view.tint == ExtraTint::Warning, "An urgent extra comes first");
    s.duePreview = true; s.dueSeconds = 120;
    expect(presentNotch(s).activity == NotchActivity::Due, "after a task that is due");
    expect(describeActivity(NotchActivity::Extra, s).extra == 3, "Described the same way");
    NotchView a(urgent), b(urgent); b.tint = ExtraTint::Danger;
    expect(!(a == b) && a == NotchView(urgent), "A change of color redraws the notch");
}
}
int main() {
    try {
        methods(); ramadan(); log(); tasbih(); preferences(); notch();
        std::cout << "PASS: " << checks << " checks (new prayer methods, Ramadan, prayer log, tasbih, adhkar and notch extras).\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL after " << checks << " checks: " << e.what() << "\n";
        return 1;
    }
}
