#include "timers_window.h"
#include "../domain/civil_calendar.h"

namespace dayapp {
namespace {
const int quickMinutes[] = {1, 3, 5, 10, 15, 30, 60};
const wchar_t* quickNames[] = {L"1 min", L"3 min", L"5 min", L"10 min", L"15 min", L"30 min", L"1 hour"};
const int everyMinutes[] = {30, 45, 60, 90, 120};
const int awakeMinutes[] = {0, 30, 60, 120, 240, 480};
int localDay() { SYSTEMTIME t{}; GetLocalTime(&t); return civil::gregorianDay({t.wYear, t.wMonth, t.wDay}); }
}
std::int64_t utcNowMs() {
    FILETIME now{}; GetSystemTimeAsFileTime(&now);
    return static_cast<std::int64_t>((static_cast<std::uint64_t>(now.dwHighDateTime) << 32 | now.dwLowDateTime) / 10000) - 11644473600000LL;
}

TimersWindow::TimersWindow(State& state, std::function<void()> changed)
    : Panel(L"Perch.Timers", L"Timers, water and keeping awake"), state_(state), changed_(std::move(changed)) {}

void TimersWindow::build() {
    title_ = label(L"Timers", Font::Title);
    name_ = field(Name, L"Name, such as Tea", 40);
    minutes_ = field(Minutes, L"Minutes", 12);
    start_ = button(L"Start", Start);
    for (int i = 0; i < quick; ++i) quick_[i] = button(quickNames[i], Quick + i);
    empty_ = label(L"No timers running. Type minutes, such as 5, 1:30 or 1h, or choose one above.", Font::Small);
    for (int i = 0; i < rows; ++i) {
        row_[i] = art(0, L"");
        pause_[i] = button(L"Pause", Pause + i); more_[i] = button(L"+1 min", More + i); stop_[i] = button(L"Stop", Stop + i);
    }
    waterTitle_ = label(L"Water", Font::Title);
    water_ = check(L"Remind me to drink water", Water, state_.water.on);
    every_ = choice(Every, {L"Every 30 minutes", L"Every 45 minutes", L"Every hour", L"Every 1.5 hours", L"Every 2 hours"}, 2);
    std::vector<std::wstring> hours;
    for (int h = 0; h < 24; ++h) hours.push_back((h < 10 ? L"0" : L"") + number(h) + L":00");
    fromLabel_ = label(L"From", Font::Small); from_ = choice(From, hours, 9);
    untilLabel_ = label(L"Until", Font::Small); until_ = choice(Until, hours, 21);
    goalLabel_ = label(L"Daily goal", Font::Small);
    std::vector<std::wstring> goals;
    for (int g = 4; g <= 12; ++g) goals.push_back(number(g) + L" glasses");
    goal_ = choice(Goal, goals, 4);
    glass_ = button(L"I drank a glass", Glass);
    glasses_ = label(L"", Font::Strong);
    awakeTitle_ = label(L"Keep awake", Font::Title);
    awake_ = check(L"Keep this computer awake", Awake, state_.awake.on());
    awakeFor_ = choice(AwakeFor, {L"Until I turn it off", L"For 30 minutes", L"For 1 hour", L"For 2 hours", L"For 4 hours", L"For 8 hours"}, 0);
    screen_ = check(L"Keep the screen on too", Screen, true);
    awakeStatus_ = label(L"", Font::Small);
    status_ = label(L"", Font::Small);
    useStatus(status_);
}
int TimersWindow::arrange(int width) {
    bool narrow = width < 460;
    int y = 8;
    place(title_, 0, y, width, 32); y += 42;
    if (narrow) {
        place(name_, 0, y, width, 32); y += 40;
        place(minutes_, 0, y, width - 106, 32); place(start_, width - 96, y - 2, 96, 36); y += 46;
    } else {
        place(name_, 0, y, width - 226, 32); place(minutes_, width - 216, y, 110, 32); place(start_, width - 96, y - 2, 96, 36); y += 46;
    }
    int gap = 6, columns = narrow ? 4 : quick, chip = (width - gap * (columns - 1)) / columns;
    for (int i = 0; i < quick; ++i) place(quick_[i], (i % columns) * (chip + gap), y + (i / columns) * 42, chip, 36);
    y += ((quick + columns - 1) / columns) * 42 + 6;
    int count = static_cast<int>(state_.timers.all().size());
    shown_ = count;
    if (!count) { place(empty_, 0, y, width, 40); y += 48; }
    for (int i = 0; i < count; ++i) {
        if (!narrow) {
            int buttons = 3 * 76 + 2 * 6;
            place(row_[i], 0, y, width - buttons - 10, 44);
            place(pause_[i], width - buttons, y + 4, 76, 36); place(more_[i], width - buttons + 82, y + 4, 76, 36); place(stop_[i], width - 76, y + 4, 76, 36);
            y += 52;
        } else {
            int third = (width - 12) / 3;
            place(row_[i], 0, y, width, 44);
            place(pause_[i], 0, y + 50, third, 36); place(more_[i], third + 6, y + 50, third, 36); place(stop_[i], 2 * third + 12, y + 50, third, 36);
            y += 96;
        }
    }
    for (int i = 0; i < rows; ++i) for (HWND c : {row_[i], pause_[i], more_[i], stop_[i]}) ShowWindow(c, i < count ? SW_SHOWNA : SW_HIDE);
    ShowWindow(empty_, count ? SW_HIDE : SW_SHOWNA);
    y += 12;
    place(waterTitle_, 0, y, width, 32); y += 40;
    if (narrow) { place(water_, 0, y, width, 32); y += 40; place(every_, 0, y, width, 32); y += 42; }
    else { place(water_, 0, y, width - 200, 32); place(every_, width - 190, y, 190, 32); y += 42; }
    int half = (width - 12) / 2;
    place(fromLabel_, 0, y, half, 20); place(untilLabel_, half + 12, y, half, 20); y += 22;
    place(from_, 0, y, half, 32); place(until_, half + 12, y, half, 32); y += 42;
    place(goalLabel_, 0, y, half, 20); y += 22;
    place(goal_, 0, y, half, 32); place(glass_, half + 12, y - 2, half, 36); y += 42;
    place(glasses_, 0, y, width, 24); y += 36;
    place(awakeTitle_, 0, y, width, 32); y += 40;
    if (narrow) { place(awake_, 0, y, width, 32); y += 40; place(awakeFor_, 0, y, width, 32); y += 42; }
    else { place(awake_, 0, y, width - 230, 32); place(awakeFor_, width - 220, y, 220, 32); y += 42; }
    place(screen_, 0, y, width, 32); y += 38;
    place(awakeStatus_, 0, y, width, 22); y += 28;
    place(status_, 0, y, width, 40);
    return y + 44;
}
void TimersWindow::opened() { showWater(); update(); }
void TimersWindow::focusWater() { if (window_) SetFocus(water_); }
void TimersWindow::focusAwake() { if (window_) SetFocus(awake_); }
void TimersWindow::update() {
    if (!window_) return;
    auto now = utcNowMs();
    const auto& all = state_.timers.all();
    if (static_cast<int>(all.size()) != shown_) relayout();
    for (int i = 0; i < static_cast<int>(all.size()) && i < rows; ++i) {
        const auto& t = all[i];
        setText(row_[i], t.name + L", " + countdownText(t.remaining(now)) + (t.paused ? L", paused" : L" left"));
        setText(pause_[i], t.paused ? L"Resume" : L"Pause");
        redraw(row_[i]);
    }
    state_.water.today(localDay());
    setText(glasses_, number(state_.water.glasses) + L" of " + number(state_.water.goal) + L" glasses today");
    showAwake();
}
void TimersWindow::showWater() {
    if (!window_) return;
    const auto& w = state_.water;
    setChecked(water_, w.on);
    for (int i = 0; i < 5; ++i) if (everyMinutes[i] == w.every) SendMessageW(every_, CB_SETCURSEL, i, 0);
    SendMessageW(from_, CB_SETCURSEL, w.from / 60, 0); SendMessageW(until_, CB_SETCURSEL, w.until / 60, 0);
    SendMessageW(goal_, CB_SETCURSEL, std::max(0, std::min(8, w.goal - 4)), 0);
    for (HWND c : {every_, from_, until_}) EnableWindow(c, w.on);
}
void TimersWindow::showAwake() {
    if (!window_) return;
    auto& a = state_.awake;
    bool on = a.check(GetTickCount64());
    setChecked(awake_, on);
    std::wstring text = L"Windows decides when to sleep, as usual.";
    if (on) {
        text = a.until() ? L"Awake for " + countdownText(static_cast<std::int64_t>(a.until() - std::min(a.until(), GetTickCount64()))) + L" more."
                         : L"Awake until you turn it off or exit Perch.";
        if (!a.screen()) text += L" The screen may still turn off.";
    }
    setText(awakeStatus_, text);
}
void TimersWindow::startTimer(std::int64_t milliseconds) {
    auto name = windowText(name_);
    if (name.find_first_not_of(L" \t") == std::wstring::npos) name = durationName(milliseconds);
    state_.timers.add(name, milliseconds, utcNowMs());
    SetWindowTextW(name_, L""); SetWindowTextW(minutes_, L"");
    say(L"");
    changed_(); update();
}
void TimersWindow::applyAwake() {
    if (checked(awake_)) {
        int i = std::max(0, selected(awakeFor_));
        state_.awake.start(awakeMinutes[i] ? GetTickCount64() + awakeMinutes[i] * 60000ULL : 0, checked(screen_));
    } else state_.awake.stop();
    changed_(); showAwake();
}
void TimersWindow::chosen(int id) {
    auto& w = state_.water;
    switch (id) {
    case Every: { int i = selected(every_); if (i >= 0 && i < 5) { w.every = everyMinutes[i]; w.start(utcNowMs() / 1000); } break; }
    case From: w.from = std::max(0, selected(from_)) * 60; break;
    case Until: w.until = std::max(0, selected(until_)) * 60; break;
    case Goal: w.goal = std::max(0, selected(goal_)) + 4; break;
    case AwakeFor: if (state_.awake.on()) applyAwake(); return;
    default: return;
    }
    changed_(); update();
}
void TimersWindow::command(int id, int code) {
    if (code == CBN_SELCHANGE && (id == Every || id == From || id == Until || id == Goal || id == AwakeFor)) { chosen(id); return; }
    if (code != BN_CLICKED || !id) return;
    if (id == Start) {
        auto typed = windowText(minutes_);
        auto ms = parseDuration(typed);
        if (!ms) { say(typed.empty() ? L"Type the minutes first, such as 5 or 1:30." : L"Type minutes such as 5, 2.5, 1:30, 90s or 1h30.", true); SetFocus(minutes_); return; }
        startTimer(ms); SetFocus(name_); return;
    }
    if (id >= Quick && id < Quick + quick) { startTimer(quickMinutes[id - Quick] * 60000LL); return; }
    auto now = utcNowMs();
    const auto& all = state_.timers.all();
    auto timerAt = [&](int base) { int i = id - base; return i >= 0 && i < static_cast<int>(all.size()) ? all[i].id : 0; };
    if (id >= Pause && id < Pause + rows) {
        int t = timerAt(Pause);
        for (const auto& c : all) if (c.id == t) { if (c.paused) state_.timers.resume(t, now); else state_.timers.pause(t, now); break; }
        changed_(); update(); return;
    }
    if (id >= More && id < More + rows) { state_.timers.extend(timerAt(More), 60000, now); changed_(); update(); return; }
    if (id >= Stop && id < Stop + rows) { state_.timers.remove(timerAt(Stop)); changed_(); update(); SetFocus(name_); return; }
    switch (id) {
    case Water:
        state_.water.on = checked(water_);
        if (state_.water.on) state_.water.start(now / 1000);
        changed_(); showWater();
        say(state_.water.on ? L"Perch reminds you while you are at the computer, between the hours chosen." : L"");
        return;
    case Glass: state_.water.drank(now / 1000, localDay()); changed_(); update(); return;
    case Awake: applyAwake(); return;
    case Screen: if (state_.awake.on()) applyAwake(); return;
    }
}
bool TimersWindow::key(const MSG& message) {
    if (message.wParam == VK_RETURN && (GetFocus() == name_ || GetFocus() == minutes_)) {
        if (GetFocus() == name_ && GetWindowTextLengthW(minutes_) == 0) { SetFocus(minutes_); return true; }
        command(Start, BN_CLICKED); return true;
    }
    return false;
}
bool TimersWindow::draw(const DRAWITEMSTRUCT& item) {
    if (item.CtlType != ODT_STATIC) return false;
    int index = -1;
    for (int i = 0; i < rows; ++i) if (item.hwndItem == row_[i]) index = i;
    const auto& all = state_.timers.all();
    HDC dc = item.hDC; RECT r = item.rcItem;
    ui::fill(dc, r, palette.canvas);
    if (index < 0 || index >= static_cast<int>(all.size())) return true;
    const auto& t = all[index]; auto now = utcNowMs();
    ui::rounded(dc, r, static_cast<float>(px(9)), palette.surface, palette.line);
    RECT text{r.left + px(14), r.top, r.right - px(104), r.bottom - px(4)};
    ui::label(dc, t.name, text, font(Font::Normal), palette.text, DT_LEFT | DT_END_ELLIPSIS);
    RECT time{r.right - px(100), r.top, r.right - px(14), r.bottom - px(4)};
    ui::label(dc, countdownText(t.remaining(now)), time, font(Font::Strong), t.paused ? palette.muted : palette.text, DT_RIGHT);
    RECT track{r.left + px(14), r.bottom - px(9), r.right - px(14), r.bottom - px(6)};
    ui::fill(dc, track, palette.line);
    RECT lit = track; lit.right = track.left + static_cast<LONG>((track.right - track.left) * t.progress(now));
    if (lit.right > lit.left) ui::fill(dc, lit, t.paused ? palette.muted : palette.accent);
    return true;
}
}
