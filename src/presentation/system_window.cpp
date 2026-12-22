#include "system_window.h"

namespace dayapp {
SystemWindow::SystemWindow(Options& options, std::function<void()> changed)
    : Panel(L"Perch.System", L"System"), options_(options), changed_(std::move(changed)) {}

void SystemWindow::build() {
    title_ = label(L"System", Font::Title);
    for (int i = 0; i < meters; ++i) meter_[i] = art(Meter + i, L"");
    optionsTitle_ = label(L"Battery and the notch", Font::Strong);
    warn_ = check(L"Warn me when the battery is low (20% and 10%)", Warn, options_.batteryWarnings);
    peeks_ = check(L"Show the battery in the notch when the charger is connected or removed", Peeks, options_.chargerPeeks);
    inNotch_ = check(L"Show processor and memory use in the closed notch", InNotch, options_.inNotch);
    taskManager_ = button(L"Open Task Manager", TaskManager);
    status_ = label(L"", Font::Small);
    useStatus(status_);
}
int SystemWindow::arrange(int width) {
    int y = 8;
    place(title_, 0, y, width, 32); y += 42;
    drives_ = static_cast<int>(std::min<std::size_t>(readings_.drives.size(), meters - FirstDrive));
    battery_ = readings_.battery.present;
    for (int i = 0; i < meters; ++i) {
        bool shown = i < FirstDrive ? (i != Power || battery_) : i - FirstDrive < drives_;
        ShowWindow(meter_[i], shown ? SW_SHOWNA : SW_HIDE);
        if (shown) { place(meter_[i], 0, y, width, 50); y += 56; }
    }
    y += 8;
    place(optionsTitle_, 0, y, width, 24); y += 30;
    for (HWND box : {warn_, peeks_}) { EnableWindow(box, battery_); place(box, 0, y, width, 40); y += 44; }
    place(inNotch_, 0, y, width, 40); y += 50;
    place(taskManager_, 0, y, std::min(width, 200), 36); y += 46;
    place(status_, 0, y, width, 40);
    return y + 44;
}
void SystemWindow::opened() {
    setChecked(warn_, options_.batteryWarnings); setChecked(peeks_, options_.chargerPeeks); setChecked(inNotch_, options_.inNotch);
    say(readings_.battery.present ? L"" : L"This computer has no battery, so there is nothing to warn about.");
    update(readings_); // the meters show at once, before the next reading
}
void SystemWindow::update(const Readings& readings) {
    readings_ = readings;
    if (!window_) return;
    int drives = static_cast<int>(std::min<std::size_t>(readings_.drives.size(), meters - FirstDrive));
    if (drives != drives_ || readings_.battery.present != battery_) relayout();
    for (int i = 0; i < meters; ++i) {
        std::wstring name, value; double fraction = -1; bool warning = false;
        describe(i, name, value, fraction, warning);
        setText(meter_[i], name + L" " + value); // for screen readers; draw() shows the same
        redraw(meter_[i]);
    }
}
void SystemWindow::describe(int meter, std::wstring& name, std::wstring& value, double& fraction, bool& warning) const {
    const auto& r = readings_;
    switch (meter) {
    case Cpu:
        name = L"Processor"; value = r.cpu < 0 ? L"Measuring\u2026" : number(static_cast<int>(r.cpu + .5)) + L"%";
        fraction = r.cpu < 0 ? 0 : r.cpu / 100; warning = r.cpu >= 90; return;
    case Memory:
        name = L"Memory"; value = r.memoryTotal ? sizeText(static_cast<double>(r.memoryUsed)) + L" of " + sizeText(static_cast<double>(r.memoryTotal)) : L"\u2014";
        fraction = r.memoryTotal ? static_cast<double>(r.memoryUsed) / r.memoryTotal : 0; warning = fraction >= .9; return;
    case Network:
        name = L"Network"; value = r.received < 0 ? L"Measuring\u2026" : L"\u2193 " + sizeText(r.received) + L"/s   \u2191 " + sizeText(r.sent) + L"/s"; return;
    case Power: {
        const auto& b = r.battery;
        name = L"Battery";
        value = b.percent < 0 ? L"Unknown" : number(b.percent) + L"%";
        if (b.charging) value += L", charging"; else if (b.plugged) value += L", plugged in"; else if (b.secondsLeft >= 0) value += L", " + timeLeftText(b.secondsLeft);
        if (b.saver) value += L", saver on";
        fraction = b.percent < 0 ? 0 : b.percent / 100.0; warning = !b.plugged && b.percent >= 0 && b.percent <= 20; return;
    }
    default: {
        int index = meter - FirstDrive;
        if (index < 0 || index >= static_cast<int>(r.drives.size())) return;
        const auto& d = r.drives[index];
        name = L"Drive " + d.root; value = sizeText(static_cast<double>(d.free)) + L" free of " + sizeText(static_cast<double>(d.total));
        fraction = d.total ? 1.0 - static_cast<double>(d.free) / d.total : 0; warning = d.total && d.free < d.total / 10;
    }
    }
}
void SystemWindow::command(int id, int code) {
    if (code != BN_CLICKED) return;
    switch (id) {
    case Warn: options_.batteryWarnings = checked(warn_); changed_(); return;
    case Peeks: options_.chargerPeeks = checked(peeks_); changed_(); return;
    case InNotch: options_.inNotch = checked(inNotch_); changed_(); return;
    case TaskManager: {
        auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(window_, L"open", L"taskmgr.exe", nullptr, nullptr, SW_SHOWNORMAL));
        if (result <= 32) say(L"Windows did not open Task Manager.", true);
        return;
    }
    }
}
bool SystemWindow::draw(const DRAWITEMSTRUCT& item) {
    if (item.CtlType != ODT_STATIC) return false;
    int meter = static_cast<int>(item.CtlID) - Meter;
    HDC dc = item.hDC; RECT r = item.rcItem;
    ui::fill(dc, r, palette.canvas);
    if (meter < 0 || meter >= meters) return true;
    std::wstring name, value; double fraction = -1; bool warning = false;
    describe(meter, name, value, fraction, warning);
    ui::rounded(dc, r, static_cast<float>(px(9)), palette.surface, palette.line);
    RECT top{r.left + px(14), r.top + px(4), r.right - px(14), r.bottom - px(14)};
    ui::label(dc, name, top, font(Font::Normal), palette.text);
    ui::label(dc, value, top, font(Font::Strong), warning ? palette.danger : palette.text, DT_RIGHT);
    if (fraction >= 0) {
        RECT track{r.left + px(14), r.bottom - px(13), r.right - px(14), r.bottom - px(9)};
        ui::fill(dc, track, palette.line);
        RECT lit = track; lit.right = track.left + static_cast<LONG>((track.right - track.left) * std::max(0.0, std::min(1.0, fraction)));
        if (lit.right > lit.left) ui::fill(dc, lit, warning ? palette.danger : palette.accent);
    }
    return true;
}
}
