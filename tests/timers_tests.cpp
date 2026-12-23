// Timers, water reminders and keeping awake. A fake clock throughout; nothing changes Windows' sleep settings.
#include "../src/domain/countdowns.h"
#include "../src/platform/keep_awake.h"
#include "../src/domain/week.h"
#include <iostream>

using namespace dayapp;
namespace {
int checks = 0;
void expect(bool condition, const char* message) { ++checks; if (!condition) throw std::runtime_error(message); }
template <class F> bool throws(F f) { try { f(); } catch (const std::exception&) { return true; } return false; }
constexpr std::int64_t minute = 60000;
void durations() {
    expect(parseDuration(L"5") == 5 * minute && parseDuration(L" 5 ") == 5 * minute && parseDuration(L"5m") == 5 * minute, "Plain minutes");
    expect(parseDuration(L"2.5") == 150000 && parseDuration(L".5") == 30000, "Parts of a minute");
    expect(parseDuration(L"90s") == 90000 && parseDuration(L"90S") == 90000, "Seconds");
    expect(parseDuration(L"1h") == 60 * minute && parseDuration(L"1h30") == 90 * minute && parseDuration(L"1h30m") == 90 * minute && parseDuration(L"1.5h") == 90 * minute, "Hours");
    expect(parseDuration(L"1:30") == 90000 && parseDuration(L"1:00:00") == 60 * minute && parseDuration(L"0:45") == 45000, "Minutes and seconds, and hours");
    for (auto bad : {L"", L"abc", L"5x", L"1:2:3:4", L"1.5:00", L"1.2.3", L".", L"h", L"1h1h", L"-5", L"123456789"})
        expect(parseDuration(bad) == 0, "Not a duration");
    auto entry = [](const wchar_t* typed, const wchar_t* name, std::int64_t time) { auto t = parseTimer(typed); return t.name == name && t.milliseconds == time; };
    expect(entry(L"5", L"", 5 * minute) && entry(L"Tea 5", L"Tea", 5 * minute) && entry(L"  Laundry room  1h30 ", L"Laundry room", 90 * minute), "A name before the time");
    expect(entry(L"90s eggs", L"eggs", 90000) && entry(L"Tea 5 min", L"Tea", 5 * minute) && entry(L"Bread 2 hours", L"Bread", 120 * minute) && entry(L"Roast 1h 30", L"Roast", 90 * minute), "A time first, and units as words");
    expect(entry(L"Call 2 5", L"Call 2", 5 * minute) && !parseTimer(L"Tea").milliseconds && !parseTimer(L"  ").milliseconds && !parseTimer(L"Tea soon").milliseconds, "Numbers in a name, and no time at all");
    expect(countdownText(0) == L"0:00" && countdownText(1) == L"0:01" && countdownText(999) == L"0:01" && countdownText(1000) == L"0:01", "Rounded up to the second");
    expect(durationName(5 * minute) == L"5 min" && durationName(60 * minute) == L"1 hour" && durationName(120 * minute) == L"2 hours" && durationName(90000) == L"1:30", "Names for unnamed timers");
    expect(countdownText(61000) == L"1:01" && countdownText(59 * minute + 59000) == L"59:59" && countdownText(60 * minute) == L"1:00:00" && countdownText(-5) == L"0:00", "Clock text");
}
void timers() {
    Countdowns t; std::int64_t now = 1000000;
    int tea = t.add(L"  Tea\t", 3 * minute, now);
    expect(t.all().size() == 1 && t.all()[0].name == L"Tea", "Trimmed name");
    int blank = t.add(L"", minute, now);
    expect(t.all()[1].name == L"Timer" && blank != tea, "A timer without a name");
    t.add(L"a|b\nc" + std::wstring(60, L'x'), minute, now);
    expect(t.all()[2].name.find_first_of(L"|\n") == std::wstring::npos && t.all()[2].name.size() == 40, "Names cannot break the saved list");
    expect(throws([&] { t.add(L"x", 999, now); }) && throws([&] { t.add(L"x", Countdowns::longest + 1, now); }), "Between a second and a day");
    expect(t.soonest(now)->id == blank, "The one ending first is shown");
    t.pause(blank, now + 10000);
    expect(t.all()[1].paused && t.all()[1].remaining(now + 50000) == 50000, "Paused keeps what was left");
    expect(t.soonest(now + 10000)->id != blank, "A running timer is shown before a paused one");
    t.resume(blank, now + 70000);
    expect(t.all()[1].remaining(now + 70000) == 50000 && t.all()[1].ends == now + 120000, "Resumed from where it was");
    t.extend(tea, minute, now);
    expect(t.all()[0].remaining(now) == 4 * minute && t.all()[0].progress(now) == 0, "Another minute");
    t.pause(tea, now); t.extend(tea, minute, now);
    expect(t.all()[0].left == 5 * minute, "Another minute while paused");
    t.resume(tea, now);
    expect(t.all()[0].progress(now + 150000) == 0.5, "Progress");
    auto done = t.finished(now + 120000);
    expect(done.size() == 2 && done[0].id == blank && t.all().size() == 1 && t.all()[0].id == tea, "Ended timers are taken out once");
    expect(t.finished(now + 120000).empty(), "and not again");
    t.remove(tea);
    expect(t.empty() && !t.soonest(now), "Stopped");
    for (int i = 0; i < static_cast<int>(Countdowns::limit); ++i) t.add(L"n", minute, now);
    expect(throws([&] { t.add(L"n", minute, now); }), "At most eight");
}
void saved() {
    Countdowns t; std::int64_t now = 5000000;
    t.add(L"Tea", 3 * minute, now);
    int pasta = t.add(L"Pasta 2", 9 * minute, now);
    t.pause(pasta, now + minute);
    auto text = t.save();
    auto back = Countdowns::load(text);
    expect(back.save() == text, "Loads what it saved");
    expect(back.all()[1].paused && back.all()[1].name == L"Pasta 2" && back.all()[1].remaining(now + 99 * minute) == 8 * minute, "A paused timer stays paused across a restart");
    expect(back.all()[0].remaining(now + minute) == 2 * minute, "A running timer kept running while Perch was closed");
    auto damaged = Countdowns::load(L"garbage|60000 1 2 0|1 2 3 4 x|99999999999 1 1 0 too long|" + text + L"60000 5 0 0");
    expect(damaged.save() == L"60000 1 2 0 Timer|" + text, "Skips what it cannot read");
    expect(Countdowns::load(L"").empty(), "Nothing saved");
}
void water() {
    WaterReminder w;
    expect(w.within(9 * 60) && w.within(20 * 60 + 59) && !w.within(21 * 60) && !w.within(8 * 60), "Within the hours");
    w.from = 22 * 60; w.until = 2 * 60;
    expect(w.within(23 * 60) && w.within(60) && !w.within(3 * 60), "Hours that pass midnight");
    w.from = 9 * 60; w.until = 21 * 60;
    std::int64_t now = 1700000000;
    expect(!w.due(now, 12 * 60), "Off by default");
    w.on = true; w.start(now);
    expect(!w.due(now + 59 * 60, 12 * 60) && w.due(now + 60 * 60, 12 * 60), "Every hour");
    expect(!w.due(now + 60 * 60, 22 * 60), "Not outside the hours");
    w.later(now + 60 * 60);
    expect(!w.due(now + 70 * 60, 12 * 60) && w.due(now + 75 * 60, 12 * 60), "Again in 15 minutes");
    w.drank(now + 75 * 60, 100);
    expect(w.glasses == 1 && !w.due(now + 130 * 60, 12 * 60) && w.due(now + 135 * 60, 12 * 60), "A glass starts the hour again");
    expect(w.today(100) == 1 && w.today(101) == 0, "A new day starts at zero");
    w.drank(now, 101); w.goal = 10; w.every = 45;
    auto back = WaterReminder::load(w.save());
    expect(back.save() == w.save() && back.on && back.glasses == 1 && back.every == 45, "Loads what it saved");
    expect(!WaterReminder::load(L"1 5 0 0 8 0 0 0").on && !WaterReminder::load(L"1 60 0 2000 8 0 0 0").on && !WaterReminder::load(L"junk").on, "Ignores what it cannot use");
}
void awake() {
    KeepAwake a(false);
    expect(!a.on() && !a.check(0), "Off at first");
    a.start(0, true);
    expect(a.on() && a.check(999999999) && a.until() == 0 && a.screen(), "Until turned off");
    a.stop();
    expect(!a.on(), "Turned off");
    a.start(5000, false);
    expect(a.check(4999) && !a.check(5000) && !a.on() && !a.screen(), "For a while");
}
void weeks() {
    using namespace civil;
    struct Case { Date date; int year, week; } cases[] = {
        {{2026, 12, 22}, 2026, 52}, {{2026, 12, 31}, 2026, 53}, {{2027, 1, 3}, 2026, 53}, {{2027, 1, 4}, 2027, 1},
        {{2021, 1, 3}, 2020, 53}, {{2024, 12, 30}, 2025, 1}, {{2025, 12, 28}, 2025, 52}, {{2026, 1, 1}, 2026, 1}, {{2008, 12, 29}, 2009, 1}};
    for (const auto& c : cases) {
        auto week = isoWeek(gregorianDay(c.date));
        expect(week.year == c.year && week.week == c.week, "ISO week numbers");
    }
    expect(dayOfYear(gregorianDay({2026, 12, 22})) == 356 && dayOfYear(gregorianDay({2024, 12, 31})) == 366 && daysInYear(2024) == 366 && daysInYear(2026) == 365, "Day of the year");
}
}
int main() {
    try {
        durations(); timers(); saved(); water(); awake(); weeks();
        std::cout << "PASS: " << checks << " checks (timers, water reminders, keeping awake, week numbers; fake clock, no sleep setting changed).\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL after " << checks << " checks: " << e.what() << "\n";
        return 1;
    }
}
