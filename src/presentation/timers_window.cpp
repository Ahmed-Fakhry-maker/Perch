#include "timers_window.h"
#include "../domain/civil_calendar.h"

namespace dayapp {
using ui::Canvas; using ui::Icon; using ui::Type;
using Look = ui::Parts::Look;
namespace {
const int quickMinutes[] = {5, 10, 25, 1, 3, 15, 30, 60};
const wchar_t* quickNames[] = {L"5 min", L"10 min", L"25 min", L"1 min", L"3 min", L"15 min", L"30 min", L"1 hour"};
const int everyMinutes[] = {30, 45, 60, 90, 120};
const int awakeMinutes[] = {30, 60, 120, 240, 480, 0};
const wchar_t* awakeNames[] = {L"30 min", L"1 hour", L"2 hours", L"4 hours", L"8 hours", L"Until I turn it off"};
int localDay() { SYSTEMTIME t{}; GetLocalTime(&t); return civil::gregorianDay({t.wYear, t.wMonth, t.wDay}); }
std::wstring clockText(int minutes) { return (minutes < 600 ? L"0" : L"") + number(minutes / 60) + (minutes % 60 < 10 ? L":0" : L":") + number(minutes % 60); }
// A small round button in the accent color.
void playButton(Canvas& c) {
    const auto& p = c.p;
    c.box(2, 2, c.width - 4, c.height - 4, c.width / 2. - 2, p.highContrast ? p.selected : ui::blend(p.accent, p.accentHover, c.heat));
    c.icon(Icon::Play, c.width / 2. - 8, c.height / 2. - 8, 16, p.accentText, true);
}
}
std::int64_t utcNowMs() {
    FILETIME now{}; GetSystemTimeAsFileTime(&now);
    return static_cast<std::int64_t>((static_cast<std::uint64_t>(now.dwHighDateTime) << 32 | now.dwLowDateTime) / 10000) - 11644473600000LL;
}

TimersWindow::TimersWindow(TimersState& state, std::function<void()> changed)
    : Board(L"Perch.Timers", L"Timers"), state_(state), changed_(std::move(changed)) {}
void TimersWindow::make() {
    entry_ = parts.field(Entry, L"New timer", L"5, 90s, 1h30 or 1:30", 60, inField);
    parts.tip(entry_, L"Minutes, with a name if you like: Tea 5");
    start_ = parts.press(Start, L"Start timer", playButton, true);
    for (int i = 0; i < quick; ++i) quick_[i] = parts.action(Quick + i, quickNames[i], Look::Secondary);
    for (int i = 0; i < most; ++i) {
        pause_[i] = parts.headerButton(Pause + i, Icon::Pause, L"Pause", true, true);
        stop_[i] = parts.headerButton(Stop + i, Icon::Close, L"Stop", true);
        more_[i] = parts.card(More + i, Icon::Add, L"Add a minute");
        card_[i] = parts.picture(L"", [this, i](Canvas& c) {
            if (i >= count()) return;
            const auto& t = state_.timers.all()[i]; auto now = utcNowMs(); double right = c.width * 148 / 236.;
            c.card();
            c.text(t.name, 14, 10, right, Type::Small, c.muted());
            c.text(countdownText(t.remaining(now)), 14, 28, right, Type::Huge, t.paused ? c.muted() : c.text());
            c.bar(14, 76, c.width - 28, t.progress(now), t.paused ? c.muted() : c.accent());
        });
    }
    empty_ = parts.picture(L"No timers running. Type the minutes, such as 5 or Tea 5, or choose a time.", [](Canvas& c) {
        c.card(); c.icon(Icon::Hourglass, 16, 16, 20, c.accent());
        c.text(L"No timers running", 48, 14, c.width - 14, Type::Body, c.text());
        c.text(L"Type the minutes, or a name first, such as Tea 5.", 16, 46, c.width - 14, Type::Small, c.muted());
        c.text(L"They keep counting while the notch is closed.", 16, 64, c.width - 14, Type::Small, c.muted());
    });
}
ui::Board::Rows TimersWindow::rows() const { return {timerPages() + (count() > 4 ? 2 : 1), 1}; }
void TimersWindow::compose(int from) {
    put(entry_, 0, 0, 232, 44); putInside(start_, 232, 0);
    int pages = timerPages(), all = shown_ = count();
    if (from < pages) {
        for (int i = 0; i < 3; ++i) put(quick_[i], 80 * i, 52, 72, 44);
        if (!all) put(empty_, 240, 0, 480, 96);
        for (int i = 0; i < 2 && from * 2 + i < all; ++i) {
            int timer = from * 2 + i; double x = 240 + 244 * i;
            put(card_[timer], x, 0, 236, 96); put(pause_[timer], x + 152, 24, 36, 36); put(stop_[timer], x + 192, 24, 36, 36);
        }
        return;
    }
    // The other times, and another minute for each timer.
    int start = (from - pages) * 4;
    for (int i = 0; i < 2; ++i) put(quick_[3 + i], 120 * i, 52, 112, 44);
    for (int i = 0; i < 3; ++i) put(quick_[5 + i], 240 + 162.67 * i, all ? 0 : 52, 154.67, 44);
    if (all <= 4) for (int i = 0; i < all; ++i) put(more_[i], 240 + i % 4 * 122, 52, 114, 44);
    else for (int i = start; i < std::min(all, start + 4); ++i) put(more_[i], 240 + i % 4 * 122, 52, 114, 44);
}
void TimersWindow::update() {
    if (!window_) return;
    if (count() != shown_) relayout();
    auto now = utcNowMs(); const auto& all = state_.timers.all();
    for (int i = 0; i < count(); ++i) {
        const auto& t = all[i];
        parts.title(card_[i], t.name + L", " + countdownText(t.remaining(now)) + (t.paused ? L", paused" : L" left"));
        parts.title(pause_[i], (t.paused ? L"Resume " : L"Pause ") + t.name); parts.picture(pause_[i], t.paused ? Icon::Play : Icon::Pause);
        parts.title(stop_[i], L"Stop " + t.name); parts.title(more_[i], L"+1 min"); parts.state(more_[i], t.name);
        if (IsWindowVisible(card_[i])) parts.redraw(card_[i]);
    }
}
void TimersWindow::add(const std::wstring& name, std::int64_t milliseconds) {
    state_.timers.add(name.empty() ? durationName(milliseconds) : name, milliseconds, utcNowMs());
    changed_(); update(); scrollTo(timerPages() - 1); // where the new one is
}
void TimersWindow::command(int id, int code) {
    if (id == Entry && code == EN_CHANGE) { parts.wrong(entry_, false); return; }
    if (code != BN_CLICKED || !id) return;
    if (id == Start) {
        auto typed = windowText(entry_); auto timer = parseTimer(typed);
        if (!timer.milliseconds) {
            parts.wrong(entry_, true); SetFocus(entry_);
            say(typed.find_first_not_of(L" \t") == std::wstring::npos ? L"Type the minutes first, such as 5 or Tea 5." : L"Type minutes such as 5, 2.5, 1:30, 90s or 1h30.", true); return;
        }
        add(timer.name, timer.milliseconds); SetWindowTextW(entry_, L""); say(L""); SetFocus(entry_); return;
    }
    if (id >= Quick && id < Quick + quick) { add(L"", quickMinutes[id - Quick] * 60000LL); return; }
    auto now = utcNowMs(); const auto& all = state_.timers.all();
    int index = id >= Stop ? id - Stop : id >= More ? id - More : id - Pause;
    if (id < Pause || index < 0 || index >= count()) return;
    int timer = all[index].id;
    if (id >= Stop) {
        state_.timers.remove(timer); changed_(); update();
        HWND next = stop_[std::min(index, std::max(0, count() - 1))]; SetFocus(count() && IsWindowVisible(next) ? next : entry_); return;
    }
    if (id >= More) state_.timers.extend(timer, 60000, now);
    else if (all[index].paused) state_.timers.resume(timer, now); else state_.timers.pause(timer, now);
    changed_(); update();
}
bool TimersWindow::key(const MSG& message) {
    if (message.wParam == VK_RETURN && GetFocus() == entry_) { command(Start, BN_CLICKED); return true; }
    return Board::key(message);
}

WaterWindow::WaterWindow(TimersState& state, std::function<void()> changed)
    : Board(L"Perch.Water", L"Water"), state_(state), changed_(std::move(changed)) {}
std::wstring WaterWindow::next() const {
    const auto& w = state_.water;
    if (!w.on) return L"Reminders off";
    SYSTEMTIME local{}; GetLocalTime(&local); int now = local.wHour * 60 + local.wMinute;
    int due = now + static_cast<int>(std::max<std::int64_t>(0, w.next - utcNowMs() / 1000 + 59) / 60);
    return L"Next at " + clockText(due < 1440 && w.within(due) ? due : w.from); // outside the hours, the next start
}
void WaterWindow::make() {
    ring_ = parts.ring(0, Icon::Water, L"Glasses today", true);
    glass_ = parts.action(Glass, L"I drank one", Look::Primary, true);
    remind_ = parts.toggle(Remind, Icon::Alarm, L"Remind me to drink", state_.water.on);
    every_ = parts.choice(Every, Icon::Sync, L"Every", {L"30 min", L"45 min", L"Hour", L"1.5 hours", L"2 hours"}, 2, true);
    std::vector<std::wstring> hours, goals;
    for (int h = 0; h < 24; ++h) hours.push_back(clockText(h * 60));
    for (int g = 4; g <= 12; ++g) goals.push_back(number(g) + L" glasses");
    from_ = parts.choice(From, Icon::Light, L"From", hours, 9, true); until_ = parts.choice(Until, Icon::Dark, L"Until", hours, 21, true);
    goal_ = parts.choice(Goal, Icon::Water, L"Daily goal", goals, 4, true);
    card_ = parts.picture(L"", [this](Canvas& c) {
        const auto& w = state_.water; double right = c.width * 214 / 340.;
        c.card(); c.text(number(w.glasses) + L" of " + number(w.goal), 100, 14, right, Type::Huge, c.text());
        c.text(next(), 100, 56, right, Type::Small, c.muted());
    });
    about_ = parts.picture(L"The reminder waits while you are away. It comes only while you use the computer, between the hours you chose.", [](Canvas& c) {
        c.card(); c.icon(Icon::Info, 16, 14, 20, c.accent());
        c.text(L"The reminder waits while you are away", 46, 13, c.width - 14, Type::Body, c.text());
        c.lines(L"It comes only while you use the computer, between the hours you chose. The count starts again each day.", 16, 45, c.width - 14, 2, 18, Type::Small, c.muted());
    });
}
void WaterWindow::compose(int from) {
    if (from) { put(goal_, 0, 0, 232, 44); put(about_, 240, 0, 480, 96); return; }
    put(card_, 0, 0, 340, 96); put(ring_, 16, 16, 64, 64); put(glass_, 218, 30, 108, 36); put(remind_, 348, 0, 372, 44);
    put(every_, 348, 52, 118.67, 44); put(from_, 474.67, 52, 118.67, 44); put(until_, 601.33, 52, 118.67, 44);
}
void WaterWindow::update() {
    if (!window_) return;
    auto& w = state_.water; w.today(localDay());
    parts.turn(remind_, w.on);
    for (int i = 0; i < 5; ++i) if (everyMinutes[i] == w.every && selected(every_) != i) SendMessageW(every_, CB_SETCURSEL, i, 0);
    auto pick = [](HWND list, int item) { if (selected(list) != item) SendMessageW(list, CB_SETCURSEL, item, 0); };
    pick(from_, w.from / 60); pick(until_, w.until / 60); pick(goal_, std::max(0, std::min(8, w.goal - 4)));
    for (HWND c : {every_, from_, until_}) if ((IsWindowEnabled(c) != FALSE) != w.on) EnableWindow(c, w.on);
    parts.progress(ring_, w.goal ? w.glasses / static_cast<double>(w.goal) : 0);
    parts.title(card_, number(w.glasses) + L" of " + number(w.goal) + L" glasses today. " + next()); parts.redraw(card_);
}
void WaterWindow::command(int id, int code) {
    auto& w = state_.water; auto now = utcNowMs() / 1000;
    if (code == CBN_SELCHANGE) switch (id) {
    case Every: w.every = everyMinutes[std::max(0, selected(every_))]; w.start(now); break;
    case From: w.from = std::max(0, selected(from_)) * 60; break;
    case Until: w.until = std::max(0, selected(until_)) * 60; break;
    case Goal: w.goal = std::max(0, selected(goal_)) + 4; break;
    default: return;
    } else if (code == BN_CLICKED && id == Remind) { w.on = ui::Parts::on(remind_); if (w.on) w.start(now); }
    else if (code == BN_CLICKED && id == Glass) w.drank(now, localDay());
    else return;
    changed_(); update();
}

AwakeWindow::AwakeWindow(TimersState& state, std::function<void()> changed)
    : Board(L"Perch.Awake", L"Awake"), state_(state), changed_(std::move(changed)) {}
void AwakeWindow::make() {
    release_ = parts.action(Release, L"Turn off", Look::Secondary, true); parts.onChosen(release_, true);
    for (int i = 0; i < choices; ++i) for_[i] = parts.action(For + i, awakeNames[i], Look::Secondary);
    screen_ = parts.toggle(Screen, Icon::Window, L"Keep the screen on too", true);
    card_ = parts.picture(L"", [this](Canvas& c) {
        const auto& a = state_.awake; c.card(a.on());
        c.icon(Icon::Awake, 16, 15, 20, c.p.highContrast ? c.text() : c.accent());
        c.text(a.on() ? L"Staying awake" : L"Windows decides", 48, 14, c.width - 14, Type::Body, c.text());
        if (!a.on()) {
            c.text(L"Your computer sleeps as usual.", 16, 46, c.width - 10, Type::Small, c.muted());
            c.text(L"Choose how long to stay awake.", 16, 64, c.width - 10, Type::Small, c.muted()); return;
        }
        auto left = static_cast<std::int64_t>(a.until() - std::min(a.until(), GetTickCount64()));
        c.text(a.until() ? L"For " + countdownText(left) + L" more" : L"Until you turn it off", 16, 46, c.width * 150 / 252., Type::Small, c.accent());
        c.text(a.screen() ? L"The screen stays on" : L"The screen may sleep", 16, 64, c.width * 150 / 252., Type::Small, c.muted());
    });
}
void AwakeWindow::compose(int) {
    put(card_, 0, 0, 252, 96); wasOn_ = state_.awake.on(); if (wasOn_) put(release_, 156, 48, 84, 36);
    for (int i = 0; i < 5; ++i) put(for_[i], 260 + 93.6 * i, 0, 85.6, 44);
    put(for_[5], 260, 52, 180, 44); put(screen_, 448, 52, 272, 44);
}
void AwakeWindow::update() {
    if (!window_) return;
    auto& a = state_.awake; bool on = a.check(GetTickCount64());
    if (on != wasOn_) relayout();
    if (on) parts.turn(screen_, a.screen());
    parts.title(card_, !on ? L"Windows decides. Your computer sleeps as usual."
        : L"Staying awake " + (a.until() ? L"for " + countdownText(static_cast<std::int64_t>(a.until() - std::min(a.until(), GetTickCount64()))) + L" more" : std::wstring(L"until you turn it off")));
    parts.redraw(card_);
}
void AwakeWindow::command(int id, int code) {
    if (code != BN_CLICKED) return;
    auto& a = state_.awake; auto now = GetTickCount64();
    if (id >= For && id < For + choices) { int minutes = awakeMinutes[id - For]; a.start(minutes ? now + minutes * 60000ULL : 0, ui::Parts::on(screen_)); }
    else if (id == Release) a.stop();
    else if (id == Screen) { if (a.on()) a.start(a.until(), ui::Parts::on(screen_)); }
    else return;
    changed_(); update();
}
}
