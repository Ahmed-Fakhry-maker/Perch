#include "local_calendar_window.h"
#include "../domain/civil_calendar.h"
#include "../domain/umm_al_qura.h"
#include "../platform/google_time.h"
#include "../platform/task_time.h"

namespace dayapp {
using ui::Canvas; using ui::Icon; using ui::Type;
using Look = ui::Parts::Look;
namespace {
const int firstAllowed = civil::gregorianDay({1971,1,1}), lastAllowed = civil::gregorianDay({2999,12,31});
const wchar_t* weekdayNames[] = {L"Sun", L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat"};
int allowed(int day) { return std::max(firstAllowed, std::min(lastAllowed, day)); }
std::wstring hijriText(int day) {
    if (!ummalqura::supported(day)) return L"No Hijri date";
    auto date = ummalqura::fromDay(day); return number(date.day) + L" " + civil::monthName(date.month, true) + L" " + number(date.year);
}
}
LocalCalendarWindow::LocalCalendarWindow(GoogleClock& clock) : Board(L"Perch.LocalCalendar", L"Calendar"), clock_(clock) {}
HWND LocalCalendarWindow::show(HWND parent, SYSTEMTIME initial, std::function<void(SYSTEMTIME)> apply, bool useCurrentTime) {
    apply_ = std::move(apply); initial_ = initial; following_ = useCurrentTime; forTask_ = !useCurrentTime;
    selected_ = allowed(civil::gregorianDay({initial.wYear, initial.wMonth, initial.wDay})); start_ = selected_ - civil::weekday(selected_);
    return Board::show(parent);
}
void LocalCalendarWindow::make() {
    SYSTEMTIME now{}; GetLocalTime(&now); today_ = civil::gregorianDay({now.wYear, now.wMonth, now.wDay});
    for (int i = 0; i < days; ++i) cell_[i] = parts.press(FirstDay + i, L"", [this, i](Canvas& c) {
        int day = start_ + i; bool chosen = day == selected_, today = day == today_; const auto& p = c.p;
        if (p.highContrast) { c.card(false, ui::compact::partRadius); if (chosen) c.box(0, 0, c.width, c.height, ui::compact::partRadius, p.selected); }
        else c.card(chosen, ui::compact::partRadius, ui::blend(p.accent, p.accentHover, c.heat)); // slides from the day chosen before
        double on = c.chosen(chosen);
        COLORREF main = ui::blend(today ? c.accent() : c.text(), p.accentText, on), quiet = ui::blend(today ? c.accent() : c.muted(), p.accentText, on);
        auto number = civil::number(civil::gregorianDate(day).day); double middle = c.width / 2.;
        if (!ummalqura::supported(day)) { c.text(number, 0, 8, c.width, chosen ? Type::Strong : Type::Body, main, Canvas::Side::Center); return; }
        c.text(number, 2, 8, middle + 2, chosen ? Type::Strong : Type::Body, main, Canvas::Side::Right);
        c.text(civil::number(ummalqura::fromDay(day).day), middle + 4, 11, c.width, Type::Small, quiet);
    });
    parts.group(std::vector<HWND>(cell_, cell_ + days));
    earlier_ = parts.headerButton(Earlier, Icon::PageUp, L"Two weeks earlier"); later_ = parts.headerButton(Later, Icon::PageDown, L"Two weeks later");
    month_ = parts.press(Today, L"", [this](Canvas& c) {
        auto middle = civil::gregorianDate(allowed(start_ + 6)); if (c.heat > 0) c.card(false, ui::compact::partRadius);
        c.text(std::wstring(civil::monthName(middle.month)).substr(0, 3) + L" " + number(middle.year), 0, 8, c.width, Type::Small, c.text(), Canvas::Side::Center);
    });
    parts.tip(month_, L"Back to today");
    use_ = parts.action(Apply, L"", Look::Primary); sync_ = parts.action(SyncClock, L"Sync clock", Look::Quiet);
    date_ = parts.field(DateField, L"Date, as year-month-day", L"2026-12-31", 10); go_ = parts.action(Go, L"Go to this date", Look::Secondary);
    force_ = parts.action(ForceWindows, L"Set Windows clock", Look::Secondary); back_ = parts.action(Dates, L"Back to dates", Look::Secondary);
    parts.tip(force_, L"Sets the date and time of Windows from Perch's clock. Windows asks for permission.");
    card_ = parts.picture(L"", [this](Canvas& c) {
        auto date = civil::gregorianDate(selected_); c.card();
        c.text(std::wstring(weekdayNames[civil::weekday(selected_)]) + L" " + number(date.day), 16, 10, c.width - 8, Type::Huge, c.text());
        c.text(std::wstring(civil::monthName(date.month)) + L" " + number(date.year), 16, 49, c.width - 8, Type::Small, c.text());
        c.text(hijriText(selected_), 16, 67, c.width - 8, Type::Small, c.accent());
    });
    weekdays_ = parts.picture(L"", [](Canvas& c) {
        double step = c.width / 374. * 54; // the cells below, 50 wide
        for (int i = 0; i < 7; ++i) c.text(weekdayNames[i], step * i, 0, step * i + step * 50 / 54, Type::Small, c.muted(), Canvas::Side::Center);
    });
    clockCard_ = parts.picture(L"", [this](Canvas& c) {
        c.card(); c.text(time_, 16, 8, c.width - 100, Type::Huge, c.text()); c.text(offset_, c.width - 100., 18, c.width - 16, Type::Small, c.muted(), Canvas::Side::Right);
        c.text(google_, 16, 51, c.width - 10, Type::Small, c.accent()); c.text(windows_, 16, 69, c.width - 10, Type::Small, c.muted());
    });
}
void LocalCalendarWindow::compose(int from) {
    page_ = from == 1;
    if (page_) {
        put(date_, 0, 0, 176, 44); put(go_, 0, 52, 176, 44); put(clockCard_, 184, 0, 380, 96);
        put(force_, 572, 0, 148, 44); put(back_, 572, 52, 148, 44); return;
    }
    put(card_, 0, 0, 176, 96); put(weekdays_, 188, 0, 374, 18);
    for (int i = 0; i < days; ++i) put(cell_[i], 188 + 54 * (i % 7), 20 + 39 * (i / 7), 50, 37);
    put(earlier_, 574, 1, 32, 32); put(month_, 608, 0, 76, 34); put(later_, 686, 1, 32, 32);
    put(use_, 572, 38, 148, 28); put(sync_, 572, 69, 148, 27);
}
void LocalCalendarWindow::describe() {
    if (!window_) return;
    for (int i = 0; i < days; ++i) {
        int day = start_ + i; auto text = civil::longDate(civil::gregorianDate(day)) + L"; " + ummalqura::description(day);
        if (day == selected_) text += L"; selected";
        if (day == today_) text += L"; today";
        parts.title(cell_[i], text); EnableWindow(cell_[i], day >= firstAllowed && day <= lastAllowed); parts.redraw(cell_[i]);
        // Tab stops at one day; the arrow keys do the rest.
        bool stop = day == selected_ || (i == 0 && (selected_ < start_ || selected_ >= start_ + days)); auto style = GetWindowLongPtrW(cell_[i], GWL_STYLE);
        SetWindowLongPtrW(cell_[i], GWL_STYLE, stop ? style | WS_TABSTOP : style & ~static_cast<LONG_PTR>(WS_TABSTOP));
    }
    auto middle = civil::gregorianDate(allowed(start_ + 6));
    parts.title(month_, std::wstring(civil::monthName(middle.month)) + L" " + number(middle.year) + L". Back to today"); parts.redraw(month_);
    parts.title(use_, forTask_ ? L"Use this date" : L"Use for a task");
    parts.title(card_, L"Selected: " + std::wstring(weekdayNames[civil::weekday(selected_)]) + L", " + civil::longDate(civil::gregorianDate(selected_)) + L"; " + ummalqura::description(selected_)); parts.redraw(card_);
    EnableWindow(earlier_, start_ > firstAllowed); EnableWindow(later_, start_ + days <= lastAllowed);
}
void LocalCalendarWindow::look(int start) {
    start = allowed(start); start -= civil::weekday(start);
    HWND focus = GetFocus(); bool onDay = false; for (HWND c : cell_) onDay = onDay || c == focus;
    start_ = start; describe();
    if (onDay && !(GetWindowLongPtrW(focus, GWL_STYLE) & WS_TABSTOP)) for (HWND c : cell_) if (GetWindowLongPtrW(c, GWL_STYLE) & WS_TABSTOP) SetFocus(c);
}
void LocalCalendarWindow::select(int day) {
    selected_ = allowed(day);
    if (selected_ < start_) look(selected_); else if (selected_ >= start_ + days) look(selected_ - 7); else describe();
}
void LocalCalendarWindow::months(int by) {
    auto date = civil::gregorianDate(selected_); int month = date.year * 12 + date.month - 1 + by;
    date.year = month / 12; date.month = month % 12 + 1; date.day = std::min(date.day, civil::monthDays(date.year, date.month));
    following_ = false; select(civil::gregorianDay(date));
}
void LocalCalendarWindow::opened() { scrollTo(0); SetWindowTextW(date_, L""); parts.wrong(date_, false); tick(); describe(); }
void LocalCalendarWindow::tick() {
    clock_.sync(); auto reading = clock_.read(); auto seconds = reading.utcMilliseconds / 1000; auto now = localTaskTime(seconds);
    int day = civil::gregorianDay({now.wYear, now.wMonth, now.wDay});
    if (day != today_) { today_ = day; if (following_) select(day); describe(); }
    auto two = [](int v) { return (v < 10 ? L"0" : L"") + number(v); };
    auto time = two(now.wHour) + L":" + two(now.wMinute) + L":" + two(now.wSecond), offset = utcOffsetText(utcOffsetMinutes(now, seconds));
    std::wstring google = reading.synchronized ? reading.error.empty() ? reading.httpsFallback ? L"From Google, less exact than usual" : L"From Google, exact" : L"From Google earlier. No connection now"
        : reading.syncing ? L"Asking Google for the time\u2026" : L"From this computer. Google did not answer";
    std::wstring windows;
    if (reading.syncing) windows = reading.forceWindows ? L"Setting Windows. Approve its prompt if asked" : L"Checking the Windows clock\u2026";
    else switch (reading.computerClock.status) {
    case ComputerClockStatus::Matched: windows = L"The Windows clock is right"; break;
    case ComputerClockStatus::Corrected: windows = L"The Windows clock was set"; break;
    case ComputerClockStatus::PermissionRequired: windows = reading.forceWindows ? L"Windows did not allow setting its clock" : L"The Windows clock is off. You can set it here"; break;
    case ComputerClockStatus::Cancelled: windows = L"Canceled. The Windows clock is unchanged"; break;
    case ComputerClockStatus::Failed:
        windows = reading.computerClock.error == ERROR_TIME_SKEW ? L"The Windows clock is still off. Try again" : reading.computerClock.error == ERROR_INVALID_TIME ? L"Google did not answer after approval. Try again"
            : L"Could not set the Windows clock (error " + number(reading.computerClock.error) + L")"; break;
    default: windows = L"The Windows clock is unchanged";
    }
    if (time != time_ || google != google_ || windows != windows_) {
        time_ = time; offset_ = offset; bool news = google != google_ || windows != windows_; google_ = google; windows_ = windows;
        if (news) parts.title(clockCard_, google_ + L". " + windows_ + L"."); // the seconds are not read aloud
        if (page_) parts.redraw(clockCard_);
    }
    for (HWND c : {sync_, force_}) if ((IsWindowEnabled(c) != FALSE) == reading.syncing) EnableWindow(c, !reading.syncing);
}
void LocalCalendarWindow::command(int id, int code) {
    if (id == DateField && code == EN_CHANGE) { parts.wrong(date_, false); return; }
    if (code != BN_CLICKED) return;
    if (id >= FirstDay && id < FirstDay + days) { following_ = false; select(start_ + id - FirstDay); return; }
    switch (id) {
    case Earlier: look(start_ - days); break;
    case Later: look(start_ + days); break;
    case Today: following_ = true; selected_ = today_; look(today_); break;
    case SyncClock: clock_.sync(ClockSync::Refresh); tick(); scrollTo(1); SetFocus(back_); break; // the second page says what happened
    case ForceWindows: clock_.sync(ClockSync::ForceWindows); tick(); break;
    case Dates: scrollTo(0); SetFocus(first()); break;
    case Go: {
        civil::Date date{};
        if (!civil::parseISO(windowText(date_), date)) { parts.wrong(date_, true); SetFocus(date_); say(L"Type a date such as 2026-12-31, from 1971 to 2999.", true); return; }
        say(L""); following_ = false; select(civil::gregorianDay(date)); scrollTo(0); SetFocus(first()); break;
    }
    case Apply: {
        auto date = civil::gregorianDate(selected_); SYSTEMTIME value = initial_;
        value.wYear = static_cast<WORD>(date.year); value.wMonth = static_cast<WORD>(date.month); value.wDay = static_cast<WORD>(date.day); value.wMilliseconds = 0;
        taskTimeFromLocal(value); auto chosen = apply_; ui::closeTool(window_); if (chosen) chosen(value); break;
    }
    }
}
bool LocalCalendarWindow::key(const MSG& message) {
    HWND focus = GetFocus();
    if (message.wParam == VK_RETURN && focus == date_) { command(Go, BN_CLICKED); return true; }
    if (message.wParam == VK_PRIOR || message.wParam == VK_NEXT) { if (page_) command(Dates, BN_CLICKED); else months(message.wParam == VK_NEXT ? 1 : -1); return true; }
    for (int i = 0; i < days; ++i) if (focus == cell_[i]) {
        int by = message.wParam == VK_LEFT ? -1 : message.wParam == VK_RIGHT ? 1 : message.wParam == VK_UP ? -7 : message.wParam == VK_DOWN ? 7 : 0;
        if (!by) return false;
        following_ = false; select(start_ + i + by); SetFocus(first()); return true;
    }
    return false;
}
LRESULT LocalCalendarWindow::message(UINT message, WPARAM w, LPARAM l, bool& handled) {
    if (message == WM_SHOWWINDOW) { if (w) { tick(); SetTimer(window_, 1, 500, nullptr); } else KillTimer(window_, 1); return 0; }
    return Board::message(message, w, l, handled);
}
}
