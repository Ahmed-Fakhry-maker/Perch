#include "power_window.h"
#include "../domain/civil_calendar.h"
#include "../platform/task_time.h"
#include <commctrl.h>

namespace dayapp {
using ui::Canvas; using ui::Icon; using ui::Type;
using Look = ui::Parts::Look;
namespace {
int civilDay(const SYSTEMTIME& t) { return civil::gregorianDay({t.wYear, t.wMonth, t.wDay}); }
std::wstring dayText(int day) {
    static const wchar_t* names[] = {L"Sun", L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat"};
    auto date = civil::gregorianDate(day);
    return std::wstring(names[civil::weekday(day)]) + L" " + number(date.day) + L" " + std::wstring(civil::monthName(date.month)).substr(0, 3);
}
}
PowerWindow::PowerWindow() : Board(L"Perch.PowerSchedule", L"Power schedule") {}
void PowerWindow::make() {
    shutdown_ = parts.option(Shutdown, Icon::Power, L"Shut down", true, true); restart_ = parts.option(Restart, Icon::Sync, L"Restart", false);
    date_ = parts.choice(Date, Icon::Calendar, L"Date", {}, -1, true); time_ = parts.time(Time, Icon::Clock, L"Time", L"", true);
    start_ = parts.action(Schedule, L"Schedule shutdown", Look::Primary); cancel_ = parts.action(CancelSchedule, L"Cancel schedule", Look::Quiet);
    card_ = parts.picture(L"", [this](Canvas& c) {
        std::wstring title, first, second; describe(title, first, second); bool active = schedule_.active();
        c.card(active); c.icon(active ? Icon::Power : Icon::Alert, 14, 13, 18, active ? c.accent() : c.p.important);
        c.text(title, 42, 13, c.width - 8, Type::SmallStrong, c.text());
        c.text(first, 14, 44, c.width - 8, Type::Small, active ? c.accent() : c.muted()); c.text(second, 14, 62, c.width - 8, Type::Small, c.muted());
    });
    about_ = parts.picture(L"Perch must keep running. Closing the notch is fine, and exiting Perch cancels the schedule. Missed times are skipped. Apps close without asking at the chosen time.", [](Canvas& c) {
        c.card(); c.icon(Icon::Info, 16, 14, 20, c.accent());
        c.text(L"Perch must keep running", 46, 13, c.width - 14, Type::Body, c.text());
        c.text(L"Closing the notch is fine. Exiting Perch cancels the schedule.", 16, 45, c.width - 14, Type::Small, c.muted());
        c.text(L"A time that is missed, such as during sleep, is skipped. At the chosen time apps close without asking.", 16, 63, c.width - 14, Type::Small, c.muted());
    });
    setTime(currentTime() + 3600); update();
}
void PowerWindow::compose(int from) {
    if (from) { put(about_, 0, 0, 720, 96); return; }
    put(shutdown_, 0, 0, 156, 44); put(restart_, 0, 52, 156, 44); put(date_, 164, 0, 172, 44); put(time_, 164, 52, 172, 44);
    put(card_, 344, 0, 216, 96); put(start_, 568, 0, 152, 44); put(cancel_, 568, 52, 152, 44);
}
// Fills the list of days from today, and chooses this time.
void PowerWindow::setTime(std::int64_t when) {
    auto local = localTaskTime(when), now = localTaskTime(currentTime()); firstDay_ = civilDay(now);
    SendMessageW(date_, CB_RESETCONTENT, 0, 0);
    for (int i = 0; i < days; ++i) SendMessageW(date_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(dayText(firstDay_ + i).c_str()));
    SendMessageW(date_, CB_SETCURSEL, std::max(0, std::min(days - 1, civilDay(local) - firstDay_)), 0);
    DateTime_SetSystemtime(time_, GDT_VALID, &local);
}
SYSTEMTIME PowerWindow::chosen() const {
    SYSTEMTIME clock{};
    if (DateTime_GetSystemtime(time_, &clock) != GDT_VALID || selected(date_) < 0) throw std::invalid_argument("Choose a valid date and time.");
    auto day = civil::gregorianDate(firstDay_ + selected(date_));
    clock.wYear = static_cast<WORD>(day.year); clock.wMonth = static_cast<WORD>(day.month); clock.wDay = static_cast<WORD>(day.day); clock.wSecond = clock.wMilliseconds = 0;
    return clock;
}
void PowerWindow::opened() {
    if (!schedule_.active()) {
        // A choice that has passed meanwhile gives way to an hour from now.
        std::int64_t when = 0; try { when = taskTimeFromLocal(chosen()); } catch (const std::exception&) {}
        if (when <= currentTime()) setTime(currentTime() + 3600); else if (firstDay_ != civilDay(localTaskTime(currentTime()))) setTime(when);
        state_ = State::Ready;
    }
    scrollTo(0); update();
}
void PowerWindow::describe(std::wstring& title, std::wstring& first, std::wstring& second) const {
    if (schedule_.active()) {
        auto t = localTaskTime(schedule_.due());
        title = restart() ? L"Restart scheduled" : L"Shutdown scheduled";
        first = dayText(civilDay(t)) + (t.wHour < 10 ? L" at 0" : L" at ") + number(t.wHour) + (t.wMinute < 10 ? L":0" : L":") + number(t.wMinute); second = L"You can cancel until then.";
    }
    else if (state_ == State::Missed) { title = L"The time was missed"; first = L"Nothing was started."; second = L"Choose a new time."; }
    else if (state_ == State::Started) { title = L"Windows is closing apps"; first = L"The computer goes off soon."; second = L""; }
    else { title = L"Closes every app"; first = L"Save your work before then."; second = L"You get a one-minute warning."; }
}
void PowerWindow::update() {
    if (!window_) return;
    bool active = schedule_.active(), again = ui::Parts::on(restart_);
    auto enable = [](HWND c, bool on) { if ((IsWindowEnabled(c) != FALSE) != on) EnableWindow(c, on); };
    for (HWND c : {shutdown_, restart_, date_, time_, start_}) enable(c, !active);
    enable(cancel_, active);
    parts.title(start_, again ? L"Schedule restart" : L"Schedule shutdown");
    std::wstring title, first, second; describe(title, first, second);
    parts.title(card_, title + L". " + first + L" " + second); parts.redraw(card_);
}
void PowerWindow::cancel() {
    schedule_.cancel(); state_ = State::Ready;
    if (!window_) return;
    KillTimer(window_, 1); say(L"Schedule canceled."); update();
}
void PowerWindow::start() {
    auto due = taskTimeFromLocal(chosen());
    if (!SetTimer(window_, 1, 250, nullptr)) throw std::runtime_error("Could not start the scheduler. Try again.");
    try { schedule_.schedule(ui::Parts::on(restart_) ? PowerAction::Restart : PowerAction::Shutdown, due, currentTime()); }
    catch (...) { KillTimer(window_, 1); throw; }
    say(L""); update(); SetFocus(cancel_);
}
void PowerWindow::command(int id, int code) {
    if (code != BN_CLICKED) return;
    if (id == Shutdown || id == Restart) { parts.choose(id == Restart ? restart_ : shutdown_); update(); }
    else if (id == Schedule && !schedule_.active()) start();
    else if (id == CancelSchedule && schedule_.active()) { cancel(); SetFocus(start_); }
}
void PowerWindow::timer(UINT_PTR id) {
    if (id != 1) return;
    PowerTick result;
    try { result = schedule_.tick(currentTime(), GetTickCount()); }
    catch (...) { if (!schedule_.active()) KillTimer(window_, 1); update(); throw; }
    if (result == PowerTick::Missed) { KillTimer(window_, 1); state_ = State::Missed; }
    else if (result == PowerTick::HandedToWindows) { KillTimer(window_, 1); state_ = State::Started; }
    else return;
    update();
}
LRESULT PowerWindow::message(UINT message, WPARAM w, LPARAM l, bool& handled) {
    if (message == WM_POWERBROADCAST) { if (w == PBT_APMSUSPEND && schedule_.countingDown()) cancel(); handled = true; return TRUE; }
    return Board::message(message, w, l, handled);
}
}
