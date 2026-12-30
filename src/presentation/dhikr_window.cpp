#include "dhikr_window.h"
#include "../platform/text_file.h"
#include <shellapi.h>

namespace dayapp {
using ui::Canvas; using ui::Icon; using ui::Type;
using Look = ui::Parts::Look;
namespace {
const int targets[] = {33, 34, 99, 100, 1000, 0};
constexpr int targetCount = 6, daysBack = 30;
const wchar_t* targetNames[] = {L"33", L"34", L"99", L"100", L"1,000", L"No target"};
const wchar_t* prayerNames[] = {L"Fajr", L"Dhuhr", L"Asr", L"Maghrib", L"Isha"};
const wchar_t* adhkarTemplate =
    L"# Your adhkar for the Perch tasbih: one a line. End a line with | and a number to count to it.\r\n"
    L"# Lines that start with # are notes. Save this file, then open the tasbih again.\r\n";
constexpr UINT_PTR flashTimer = 1;
const wchar_t* weekdays[] = {L"Sunday", L"Monday", L"Tuesday", L"Wednesday", L"Thursday", L"Friday", L"Saturday"};
int today() {
    SYSTEMTIME now{}; GetLocalTime(&now);
    return civil::gregorianDay({now.wYear, now.wMonth, now.wDay});
}
std::wstring dayName(int day) {
    auto date = civil::gregorianDate(day); int now = today();
    std::wstring when = day == now ? L"Today" : day == now - 1 ? L"Yesterday" : weekdays[civil::weekday(day)];
    return when + L", " + civil::number(date.day) + L" " + civil::monthName(date.month);
}
// A filled circle with a check mark, or an empty one.
void mark(Canvas& c, double x, double y, double size, bool on) {
    const auto& p = c.p;
    if (on) { c.box(x, y, size, size, size / 2, p.accent); c.icon(Icon::Check, x + size * .2, y + size * .2, size * .6, p.accentText); return; }
    c.box(x, y, size, size, size / 2, p.muted);
    c.box(x + 1.5, y + 1.5, size - 3, size - 3, size / 2 - 1.5, p.highContrast ? p.canvas : ui::blend(p.field, p.raised, c.heat));
}
}

DhikrWindow::DhikrWindow(const std::wstring& directory) : Board(L"Perch.Dhikr", L"Tasbih"), directory_(directory) {}
void DhikrWindow::load() {
    phrases_ = builtInAdhkar();
    try { auto own = parseAdhkar(readTextFile(adhkarFile())); phrases_.insert(phrases_.end(), own.begin(), own.end()); } catch (const std::exception&) {}
    auto settings = directory_ + L"\\settings.ini";
    wchar_t saved[160]{};
    GetPrivateProfileStringW(L"Extras", L"Tasbih", L"", saved, 160, settings.c_str());
    tasbih_ = Tasbih::load(saved, static_cast<int>(phrases_.size()));
    int target = static_cast<int>(GetPrivateProfileIntW(L"Extras", L"TasbihTarget", 33, settings.c_str()));
    target_ = 33;
    for (int t : targets) if (t == target) target_ = t;
}
const Dhikr& DhikrWindow::dhikr() const {
    int index = tasbih_.current();
    return phrases_[index >= 0 && index < static_cast<int>(phrases_.size()) ? index : 0];
}
std::wstring DhikrWindow::state() const {
    int goal = tasbih_.goal(target_);
    return goal > 0 ? number(tasbih_.count()) + L" of " + number(goal) : number(tasbih_.count()) + L" counted";
}
void DhikrWindow::save() const {
    auto settings = directory_ + L"\\settings.ini";
    if (!WritePrivateProfileStringW(L"Extras", L"Tasbih", tasbih_.save().c_str(), settings.c_str()) ||
        !WritePrivateProfileStringW(L"Extras", L"TasbihTarget", number(target_).c_str(), settings.c_str()))
        throw std::runtime_error("Could not save the count. Check that your data folder is writable.");
}
void DhikrWindow::make() {
    std::vector<std::wstring> names{L"After prayer"};
    for (const auto& p : phrases_) names.push_back(p.name);
    counter_ = parts.press(Count, L"", [this](Canvas& c) { drawCounter(c); });
    steps_ = parts.picture(L"", [this](Canvas& c) {
        for (int i = 0; i < listed; ++i) {
            double y = 33 * i; bool now = i == tasbih_.step(); const auto& p = phrases_[i];
            if (!c.p.highContrast) c.box(0, y, c.width, 30, 9, now ? c.p.selected : c.p.field);
            c.text(p.name, 12, y + 6, c.width - 44, now ? Type::SmallStrong : Type::Small, now ? c.accent() : c.text());
            c.text(number(p.target), 0, y + 6, c.width - 12, Type::Small, c.muted(), Canvas::Side::Right);
        }
    });
    for (int i = 0; i < listed; ++i) rows_[i] = parts.press(FirstRow + i, L"", [this, i](Canvas& c) {
        int phrase = listStart() + i; bool now = phrase == tasbih_.phrase(); c.card(now, 9);
        c.text(phrase < 0 ? L"After prayer" : phrases_[phrase].name, 12, 6, c.width - 44, now ? Type::SmallStrong : Type::Small, ui::blend(c.text(), c.accent(), c.chosen(now)));
        int target = phrase < 0 ? 100 : phrases_[phrase].target;
        if (target) c.text(number(target), 0, 6, c.width - 12, Type::Small, c.muted(), Canvas::Side::Right);
    });
    parts.group(std::vector<HWND>(rows_, rows_ + listed));
    undo_ = parts.press(Undo, L"Undo", [](Canvas& c) {
        const auto& p = c.p;
        if (p.highContrast) c.card(false, 10); else c.box(0, 0, c.width, c.height, 10, ui::blend(p.raised, p.accent, .12 * c.heat));
        double left = (c.width - 24 - c.measure(L"Undo", Type::Small)) / 2.;
        c.icon(Icon::Undo, left, 13, 18, c.accent()); c.text(L"Undo", left + 24, 13, c.width, Type::Small, c.text());
    });
    reset_ = parts.action(Reset, L"Start again", Look::Secondary);
    phrase_ = parts.choice(Phrase, Icon::Beads, L"Dhikr", names, tasbih_.phrase() + 1, true);
    targetChoice_ = parts.choice(Target, Icon::Focus, L"Count to", {targetNames, targetNames + targetCount}, 0, true);
    adhkar_ = parts.card(Adhkar, Icon::Pencil, L"Your own adhkar", L"Opens adhkar.txt");
    about_ = parts.picture(L"", [this](Canvas& c) {
        int total = tasbih_.total(today()), rounds = tasbih_.rounds();
        c.card(); c.icon(Icon::Beads, 16, 14, 20, c.accent());
        c.text(L"Today " + number(total) + (rounds ? L", " + number(rounds) + (rounds == 1 ? L" round" : L" rounds") : L""), 46, 13, c.width - 14, Type::Body, c.text());
        c.lines(L"Add your own adhkar, of any length, one a line. They appear here the next time Perch starts.", 16, 45, c.width - 14, 2, 18, Type::Small, c.muted());
    });
}
void DhikrWindow::compose(int from) {
    if (from) {
        put(phrase_, 0, 0, 356, 44); put(targetChoice_, 0, 52, 174, 44); put(adhkar_, 182, 52, 174, 44); put(about_, 364, 0, 356, 96); return;
    }
    put(counter_, 0, 0, 356, 96);
    if (afterPrayer()) put(steps_, 364, 0, 228, 96); else for (int i = 0; i < listed; ++i) put(rows_[i], 364, 33 * i, 228, 30);
    put(undo_, 600, 0, 120, 44); put(reset_, 600, 52, 120, 44);
}
int DhikrWindow::listStart() const { return std::max(-1, std::min(tasbih_.phrase() - 1, static_cast<int>(phrases_.size()) - listed)); }
void DhikrWindow::refresh() {
    if (!window_) return;
    auto pick = [](HWND list, int item) { if (selected(list) != item) SendMessageW(list, CB_SETCURSEL, item, 0); };
    pick(phrase_, tasbih_.phrase() + 1);
    for (int i = 0; i < targetCount; ++i) if (targets[i] == target_) pick(targetChoice_, i);
    if ((IsWindowEnabled(targetChoice_) != FALSE) == afterPrayer()) EnableWindow(targetChoice_, !afterPrayer()); // after prayer it is always 33, 33 and 34
    int goal = tasbih_.goal(target_);
    parts.title(counter_, L"Count " + dhikr().name + L", " + number(tasbih_.count()) + (goal ? L" of " + number(goal) : L"") + (tasbih_.reached(target_) ? L", done" : L""));
    parts.title(steps_, L"Step " + number(tasbih_.step() + 1) + L" of 3: SubhanAllah 33, Alhamdulillah 33, Allahu Akbar 34");
    for (int i = 0; i < listed; ++i) {
        int phrase = listStart() + i;
        parts.title(rows_[i], (phrase < 0 ? L"After prayer" : phrases_[phrase].name) + std::wstring(phrase == tasbih_.phrase() ? L", chosen" : L""));
    }
    parts.title(about_, L"Today " + number(tasbih_.total(today())) + L". Add your own adhkar, of any length, to adhkar.txt.");
    for (HWND c : {counter_, steps_, rows_[0], rows_[1], rows_[2], about_}) parts.redraw(c);
}
void DhikrWindow::choose(int phrase) {
    tasbih_.choose(phrase);
    if (phrase >= 0 && phrase < static_cast<int>(phrases_.size())) target_ = phrases_[phrase].target;
    save(); refresh(); relayout();
}
void DhikrWindow::press() {
    auto event = tasbih_.press(today(), target_);
    if (event != Tasbih::Event::Counted) {
        flash_ = true; SetTimer(window_, flashTimer, 900, nullptr);
        MessageBeep(MB_OK);
    }
    save(); refresh();
}
void DhikrWindow::command(int id, int code) {
    if (code == CBN_SELCHANGE) {
        if (id == Phrase) choose(selected(phrase_) - 1);
        else if (id == Target && !afterPrayer()) { target_ = targets[std::max(0, selected(targetChoice_))]; save(); refresh(); }
        return;
    }
    if (code != BN_CLICKED) return;
    switch (id) {
    case Count: press(); break;
    case Undo: tasbih_.undo(today(), target_); save(); refresh(); SetFocus(counter_); break;
    case Reset: tasbih_.reset(); save(); refresh(); SetFocus(counter_); break;
    case Adhkar: openAdhkarFile(); break;
    default: if (id >= FirstRow && id < FirstRow + listed) { choose(listStart() + id - FirstRow); SetFocus(counter_); }
    }
}
void DhikrWindow::timer(UINT_PTR id) {
    if (id != flashTimer) return;
    KillTimer(window_, flashTimer); flash_ = false; parts.redraw(counter_);
}
bool DhikrWindow::key(const MSG& message) {
    if (message.wParam == VK_BACK) { run(Undo); return true; }
    if (message.wParam == VK_ADD && GetFocus() == counter_) { run(Count); return true; }
    return Board::key(message);
}
void DhikrWindow::openAdhkarFile() {
    auto file = adhkarFile();
    if (GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES) writeTextFile(file, adhkarTemplate);
    // Notepad, not the file's association: the file must open as text.
    auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", L"notepad.exe", (L"\"" + file + L"\"").c_str(), nullptr, SW_SHOWNORMAL));
    if (result <= 32) throw std::runtime_error("Could not open adhkar.txt. Find it in the data folder.");
    say(L"Save adhkar.txt, then restart Perch to see your adhkar.");
}
void DhikrWindow::drawCounter(Canvas& c) const {
    const auto& now = dhikr(); int goal = tasbih_.goal(target_); bool done = tasbih_.reached(target_); double right = c.width - 14;
    c.card(true);
    c.ring(16, 16, 64, flash_ || done ? 1 : goal ? tasbih_.count() / static_cast<double>(goal) : 0, c.accent());
    c.text(number(tasbih_.count()), 18, 36, 78, tasbih_.count() > 9999 ? Type::Small : Type::Large, c.text(), Canvas::Side::Center);
    // The Arabic stands at the right of the name, or under it when both do not fit.
    bool arabic = now.text != now.name, beside = arabic && c.measure(now.name, Type::Large) + c.measure(now.text, Type::Body) + 16 <= right - 100;
    c.text(now.name, 100, 18, right, Type::Large, c.text());
    if (beside) c.text(now.text, 100, 20, right, Type::Body, c.muted(), Canvas::Side::Right);
    c.text(done ? afterPrayer() ? L"Complete. Press to start over" : L"Target reached. Press for another round"
        : number(tasbih_.count()) + (goal ? L" of " + number(goal) : L" counted") + L". Click or press Space", 100, 46, right, Type::Small, c.muted());
    if (afterPrayer()) c.text(L"Step " + number(tasbih_.step() + 1) + L" of 3", 100, 64, right, Type::Small, c.accent());
    else if (arabic && !beside) c.text(now.text, 100, 64, right, Type::Small, c.accent());
}

PrayerLogWindow::PrayerLogWindow(const std::wstring& directory) : Board(L"Perch.PrayerLog", L"Prayer log"), directory_(directory) {}
void PrayerLogWindow::load() {
    try { log_ = prayer::PrayerLog::load(readTextFile(directory_ + L"\\prayer-log.txt")); } catch (const std::exception&) {}
    day_ = today() - 1;
}
std::wstring PrayerLogWindow::state() const { return number(log_.count(today())) + L" of 5 today"; }
void PrayerLogWindow::set(int day, int index, bool on) {
    auto before = log_;
    log_.set(day, index, on);
    try { writeTextFile(directory_ + L"\\prayer-log.txt", log_.save()); } catch (...) { log_ = before; refresh(); throw; }
    refresh();
}
void PrayerLogWindow::make() {
    for (int i = 0; i < prayers; ++i) {
        prayers_[i] = parts.press(FirstPrayer + i, prayerNames[i], [this, i](Canvas& c) {
            bool on = log_.prayed(today(), i); c.card(on);
            c.text(prayerNames[i], 0, 12, c.width, on ? Type::SmallStrong : Type::Small, on ? c.accent() : c.text(), Canvas::Side::Center);
            mark(c, (c.width - 28) / 2., 44, 28, on);
        });
        earlierPrayers_[i] = parts.press(FirstEarlier + i, prayerNames[i], [this, i](Canvas& c) {
            bool on = log_.prayed(day_, i); c.card(on, ui::compact::rowRadius);
            mark(c, 12, 12, 20, on); c.text(prayerNames[i], 42, 13, c.width - 6, on ? Type::SmallStrong : Type::Small, on ? c.accent() : c.text());
        });
    }
    week_ = parts.press(Week, L"", [this](Canvas& c) {
        static const wchar_t* letters[] = {L"S", L"M", L"T", L"W", L"T", L"F", L"S"};
        int now = today(); double step = (c.width - 22) / 7.; c.card();
        for (int d = 0; d < 7; ++d) {
            int day = now - 6 + d; double x = 16 + step * d;
            for (int i = 0; i < prayers; ++i) {
                bool on = log_.prayed(day, i); double y = 58 - 12 * i;
                c.box(x, y, 10, 8, 3, on ? c.p.accent : c.p.highContrast ? c.p.disabledText : c.p.raised);
                if (!on && c.p.highContrast) c.box(x + 1, y + 1, 8, 6, 2, c.p.canvas);
            }
            c.text(letters[civil::weekday(day)], x - 6, 72, x + 16, day == now ? Type::SmallStrong : Type::Small, day == now ? c.accent() : c.muted(), Canvas::Side::Center);
        }
    });
    parts.tip(week_, L"Choose a day to change it");
    streak_ = parts.picture(L"", [this](Canvas& c) {
        int days = log_.streak(today()); c.card(); auto middle = Canvas::Side::Center;
        c.text(number(days), 0, 14, c.width, Type::Huge, c.text(), middle);
        c.text(days == 1 ? L"day in" : L"days in", 0, 54, c.width, Type::Small, c.muted(), middle); c.text(L"a row", 0, 70, c.width, Type::Small, c.muted(), middle);
    });
    earlier_ = parts.headerButton(Earlier, Icon::PageUp, L"The day before"); later_ = parts.headerButton(Later, Icon::PageDown, L"The day after");
    dayName_ = parts.picture(L"", [this](Canvas& c) {
        c.card(false, ui::compact::rowRadius); c.icon(Icon::Calendar, 12, 12, 20, c.accent());
        c.text(dayName(day_), 42, 13, c.width - 100, Type::Small, c.text());
        c.text(number(log_.count(day_)) + L" of 5", 0, 13, c.width - 14, Type::Small, c.muted(), Canvas::Side::Right);
    });
}
void PrayerLogWindow::compose(int from) {
    if (from) {
        put(earlier_, 0, 4, 36, 36); put(dayName_, 44, 0, 632, 44); put(later_, 684, 4, 36, 36);
        for (int i = 0; i < prayers; ++i) put(earlierPrayers_[i], 145.6 * i, 52, 137.6, 44);
        return;
    }
    for (int i = 0; i < prayers; ++i) put(prayers_[i], 86 * i, 0, 78, 96);
    put(week_, 430, 0, 190, 96); put(streak_, 628, 0, 92, 96);
}
void PrayerLogWindow::opened() {
    if (day_ >= today() || day_ < today() - daysBack) day_ = today() - 1;
    scrollTo(0); refresh();
}
void PrayerLogWindow::refresh() {
    if (!window_) return;
    int now = today();
    for (int i = 0; i < prayers; ++i) {
        parts.title(prayers_[i], std::wstring(prayerNames[i]) + (log_.prayed(now, i) ? L", prayed" : L""));
        parts.title(earlierPrayers_[i], std::wstring(prayerNames[i]) + (log_.prayed(day_, i) ? L", prayed" : L""));
        parts.redraw(prayers_[i]); parts.redraw(earlierPrayers_[i]);
    }
    int week = 0; for (int d = now - 6; d <= now; ++d) week += log_.count(d);
    int streak = log_.streak(now);
    parts.title(week_, L"The last seven days, " + number(week) + L" of 35 prayers. Choose a day to change it");
    parts.title(streak_, number(streak) + (streak == 1 ? L" day" : L" days") + L" in a row with all five prayers");
    parts.title(dayName_, dayName(day_) + L", " + number(log_.count(day_)) + L" of 5");
    if (day_ <= now - daysBack && GetFocus() == earlier_) SetFocus(later_);
    if (day_ >= now && GetFocus() == later_) SetFocus(earlier_);
    EnableWindow(earlier_, day_ > now - daysBack); EnableWindow(later_, day_ < now);
    parts.redraw(week_); parts.redraw(streak_); parts.redraw(dayName_);
}
void PrayerLogWindow::command(int id, int code) {
    if (code != BN_CLICKED) return;
    if (id == Week) {
        // The day under the pointer. From the keyboard, yesterday.
        POINT at{}; GetCursorPos(&at); RECT r{}; GetWindowRect(week_, &r);
        day_ = PtInRect(&r, at) ? today() - 6 + std::max(0, std::min(6, static_cast<int>((at.x - r.left) * 7 / std::max<LONG>(1, r.right - r.left)))) : today() - 1;
        scrollTo(1); refresh(); SetFocus(earlierPrayers_[0]);
    }
    else if (id == Earlier) { if (day_ > today() - daysBack) --day_; refresh(); }
    else if (id == Later) { if (day_ < today()) ++day_; refresh(); }
    else if (id >= FirstEarlier && id < FirstEarlier + prayers) set(day_, id - FirstEarlier, !log_.prayed(day_, id - FirstEarlier));
    else if (id >= FirstPrayer && id < FirstPrayer + prayers) set(today(), id - FirstPrayer, !log_.prayed(today(), id - FirstPrayer));
}
}
