#include "focus_window.h"

namespace dayapp {
using ui::Canvas; using ui::Icon; using ui::Type;
using Look = ui::Parts::Look;
namespace {
std::wstring clockTime(std::uint64_t milliseconds) {
    auto seconds = (milliseconds + 999) / 1000; auto two = [](std::uint64_t v) { return (v < 10 ? L"0" : L"") + std::to_wstring(v); };
    return two(seconds / 60) + L":" + two(seconds % 60);
}
}
FocusWindow::FocusWindow(FocusTimer& timer, Actions actions) : Board(L"Perch.Focus", L"Focus"), timer_(timer), do_(std::move(actions)) {}
void FocusWindow::prepare(TaskId id, const std::wstring& title) { task_ = id; title_ = title; waiting_ = id && timer_.active(); }
FocusWindow::State FocusWindow::state() const {
    if (!timer_.active()) return State::Ready;
    if (waiting_) return State::Replace;
    return timer_.phase() == FocusPhase::BreakPrompt ? State::BreakTime : timer_.phase() == FocusPhase::NextPrompt ? State::NextTime : State::Running;
}
std::wstring FocusWindow::big() const {
    switch (state()) {
    case State::Running: return clockTime(timer_.remaining(GetTickCount64()));
    case State::BreakTime: return L"Nice work";
    case State::NextTime: return L"Ready?";
    case State::Replace: return L"New focus";
    default: { int minutes = _wtoi(windowText(minutes_[0]).c_str()); return clockTime((minutes ? minutes : do_.durations().focus) * 60000ULL); }
    }
}
std::wstring FocusWindow::line() const {
    auto session = L"Session " + number(timer_.session()) + L" of " + number(FocusTimer::cycle);
    switch (state()) {
    case State::Running: return timer_.phase() == FocusPhase::Break ? L"Break" : timer_.title().empty() ? session : timer_.title();
    case State::BreakTime: return L"Time for a break?";
    case State::NextTime: return timer_.title().empty() ? L"The next session" : timer_.title();
    case State::Replace: return title_;
    default: return title_.empty() ? L"One quiet stretch" : title_;
    }
}
std::wstring FocusWindow::hint() const {
    auto today = [&] { auto day = do_.today(); return day.sessions ? L"Today " + number(day.sessions) + L", " + number(day.minutes) + L" min" : std::wstring(L"None yet today"); };
    switch (state()) {
    case State::Running:
        if (timer_.paused()) return L"Paused";
        if (timer_.phase() == FocusPhase::Break) return L"Then session " + number(timer_.completedInCycle() % FocusTimer::cycle + 1);
        return timer_.title().empty() ? number(timer_.restMinutes()) + L" min break next" : L"Session " + number(timer_.session()) + L" of " + number(FocusTimer::cycle);
    case State::BreakTime: return number(timer_.restMinutes()) + L" minutes";
    case State::Replace: return L"This one will end";
    default: return today();
    }
}
void FocusWindow::make() {
    ring_ = parts.ring(0, Icon::Focus, L"Focus session", true);
    first_ = parts.action(First, L"Start", Look::Primary, true); second_ = parts.action(Second, L"Skip", Look::Secondary, true); end_ = parts.action(End, L"End", Look::Quiet, true);
    const wchar_t* names[] = {L"Focus", L"Break", L"Long break"}; auto now = do_.durations(); const int values[] = {now.focus, now.rest, now.longRest};
    for (int i = 0; i < 3; ++i) { minutes_[i] = parts.number(Minutes + i, names[i], L"minutes"); SetWindowTextW(minutes_[i], number(values[i]).c_str()); }
    card_ = parts.picture(L"", [this](Canvas& c) {
        auto now = state(); double right = c.width * (now == State::Ready ? 282 : 224) / 440.;
        bool words = now != State::Running && now != State::Ready;
        c.card(); c.text(big(), 100, words ? 20 : 14, right, words ? Type::Large : Type::Huge, timer_.paused() ? c.muted() : c.text());
        c.text(line(), 100, 53, right, Type::Small, c.text()); c.text(hint(), 100, 70, right, Type::Small, c.muted());
    });
}
void FocusWindow::compose(int) {
    shown_ = state();
    put(card_, 0, 0, 440, 96); put(ring_, 16, 16, 64, 64);
    if (shown_ == State::Ready) put(first_, 296, 30, 128, 36);
    else {
        put(first_, 230, 30, 92, 36); put(second_, 330, 30, shown_ == State::Replace ? 100 : 48, 36);
        if (shown_ != State::Replace) put(end_, 382, 30, 48, 36);
    }
    for (int i = 0; i < 3; ++i) put(minutes_[i], 448 + 93.33 * i, 0, 85.33, 96);
}
void FocusWindow::opened() {
    auto now = timer_.active() && !waiting_ ? timer_.durations() : do_.durations(); const int values[] = {now.focus, now.rest, now.longRest};
    for (int i = 0; i < 3; ++i) { setText(minutes_[i], number(values[i])); parts.wrong(minutes_[i], false); }
    relayout(); update();
}
void FocusWindow::update() {
    if (!window_) return;
    auto now = state();
    if (now != shown_) relayout();
    const wchar_t* names[][2] = {{L"Start", L""}, {timer_.paused() ? L"Resume" : L"Pause", L"Skip"}, {L"Start break", L"Skip"}, {L"Start next", L"Skip"}, {L"Replace", L"Keep this one"}};
    auto name = names[static_cast<int>(now)]; parts.title(first_, name[0]); parts.title(second_, name[1]);
    EnableWindow(second_, now != State::NextTime);
    // While a session is on, its lengths are shown and stay as they are.
    bool typing = now == State::Ready || now == State::Replace;
    for (HWND field : minutes_) if (((GetWindowLongPtrW(field, GWL_STYLE) & ES_READONLY) == 0) != typing) SendMessageW(field, EM_SETREADONLY, !typing, 0);
    parts.progress(ring_, timer_.active() ? timer_.timing() ? 1 - timer_.progress(GetTickCount64()) : 0 : 1);
    parts.picture(ring_, timer_.phase() == FocusPhase::Break || now == State::BreakTime ? Icon::Break : Icon::Focus);
    parts.title(card_, big() + L". " + line() + L". " + hint()); parts.redraw(card_);
}
void FocusWindow::begin() {
    int values[3]{};
    for (int i = 0; i < 3; ++i) {
        values[i] = _wtoi(windowText(minutes_[i]).c_str());
        if (values[i] >= 1 && values[i] <= 120) continue;
        parts.wrong(minutes_[i], true); SetFocus(minutes_[i]); SendMessageW(minutes_[i], EM_SETSEL, 0, -1);
        say(L"Choose whole minutes from 1 to 120.", true); return;
    }
    FocusDurations lengths; lengths.focus = values[0]; lengths.rest = values[1]; lengths.longRest = values[2];
    auto id = task_; auto title = title_; waiting_ = false; task_ = 0; title_.clear();
    do_.start(id, title, lengths); say(L""); update(); SetFocus(first_);
}
void FocusWindow::command(int id, int code) {
    if (id >= Minutes && id < Minutes + 3) {
        if (code == EN_CHANGE && card_) { parts.wrong(minutes_[id - Minutes], false); if (shown_ == State::Ready) parts.redraw(card_); }
        return;
    }
    if (code != BN_CLICKED) return;
    auto ticks = GetTickCount64(); auto now = state();
    if (id == First && (now == State::Ready || now == State::Replace)) { begin(); return; }
    if (id == Second && now == State::Replace) { waiting_ = false; task_ = 0; title_.clear(); opened(); return; }
    if (id == First) {
        if (now == State::BreakTime) timer_.startBreak(ticks); else if (now == State::NextTime) timer_.startNext(ticks);
        else if (timer_.paused()) timer_.resume(ticks); else timer_.pause(ticks);
    } else if (id == Second) timer_.skip(); else if (id == End) timer_.end(); else return;
    do_.changed(); update();
}
// Up and Down change the minutes by one, and Enter starts.
bool FocusWindow::key(const MSG& message) {
    HWND focus = GetFocus();
    for (HWND field : minutes_) if (focus == field && !(GetWindowLongPtrW(field, GWL_STYLE) & ES_READONLY)) {
        if (message.wParam == VK_RETURN) { command(First, BN_CLICKED); return true; }
        if (message.wParam != VK_UP && message.wParam != VK_DOWN) break;
        SetWindowTextW(field, number(FocusDurations::clamp(_wtoi(windowText(field).c_str()) + (message.wParam == VK_UP ? 1 : -1))).c_str());
        SendMessageW(field, EM_SETSEL, 0, -1); return true;
    }
    return Board::key(message);
}
}
