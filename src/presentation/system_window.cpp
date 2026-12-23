#include "system_window.h"
#include <shellapi.h>

namespace dayapp {
using ui::Canvas; using ui::Icon; using ui::Type;
using Look = ui::Parts::Look;
SystemWindow::SystemWindow(Options& options, std::function<void()> changed)
    : Board(L"Perch.System", L"System"), options_(options), changed_(std::move(changed)) {}

void SystemWindow::make() {
    for (int i = 0; i < meters; ++i) meter_[i] = parts.picture(L"", [this, i](Canvas& c) { drawMeter(c, i); });
    warn_ = parts.toggle(Warn, Icon::Battery, L"Low battery warnings", options_.batteryWarnings); parts.tip(warn_, L"At 20% and at 10%");
    peeks_ = parts.toggle(Peeks, Icon::Power, L"Charger notices", options_.chargerPeeks); parts.tip(peeks_, L"Shows the battery in the notch when the charger is connected or removed");
    inNotch_ = parts.toggle(InNotch, Icon::NotchSystem, L"In the closed notch", options_.inNotch); parts.tip(inNotch_, L"Shows processor and memory use when nothing else is going on");
    taskManager_ = parts.card(TaskManager, Icon::Gauge, L"Task Manager", L"Opens in Windows");
    about_ = parts.picture(L"", [this](Canvas& c) {
        bool battery = readings_.battery.present;
        c.setting(battery ? Icon::Battery : Icon::Info, battery ? L"Warnings come at 20% and at 10%" : L"This computer has no battery", battery ? L"They stay until you choose OK." : L"There is nothing to warn about.");
    });
}
std::vector<int> SystemWindow::present() const {
    int drives = static_cast<int>(std::min<std::size_t>(readings_.drives.size(), meters - FirstDrive));
    std::vector<int> list{Cpu, Memory, Network};
    if (drives) list.push_back(FirstDrive);
    if (readings_.battery.present) list.push_back(Power);
    for (int i = 1; i < drives; ++i) list.push_back(FirstDrive + i);
    return list;
}
void SystemWindow::compose(int from) {
    if (from >= pages()) {
        put(warn_, 0, 0, 234.67, 44); put(peeks_, 242.67, 0, 234.67, 44); put(inNotch_, 485.33, 0, 234.67, 44);
        put(taskManager_, 0, 52, 234.67, 44); put(about_, 242.67, 52, 477.33, 44); return;
    }
    // Four or fewer share the whole row.
    int all = static_cast<int>(order_.size()), columns = pages() == 1 ? std::max(1, all) : inRow; double step = 728. / columns;
    for (int i = 0; i < inRow && from * inRow + i < all; ++i) put(meter_[order_[from * inRow + i]], step * i, 0, step - 8, 96);
}
void SystemWindow::opened() {
    parts.turn(warn_, options_.batteryWarnings); parts.turn(peeks_, options_.chargerPeeks); parts.turn(inNotch_, options_.inNotch);
    scrollTo(0); refresh(); // the meters show at once, before the next reading
}
void SystemWindow::update(const Readings& readings) {
    readings_ = readings;
    auto now = GetTickCount64();
    if (now - updatedAt_ > 5000) for (auto& h : history_) h.clear(); // the tool was closed meanwhile
    updatedAt_ = now;
    auto keep = [](std::vector<double>& h, double value) { if (value < 0) return; h.push_back(value); if (h.size() > remembered) h.erase(h.begin()); };
    keep(history_[Cpu], readings.cpu < 0 ? -1 : readings.cpu / 100);
    keep(history_[Memory], readings.memoryTotal ? static_cast<double>(readings.memoryUsed) / readings.memoryTotal : -1);
    keep(history_[Network], readings.received < 0 ? -1 : readings.received + std::max(0., readings.sent));
    refresh();
}
void SystemWindow::refresh() {
    if (!window_) return;
    auto now = present(); if (now != order_) { order_ = now; relayout(); }
    for (HWND box : {warn_, peeks_}) if ((IsWindowEnabled(box) != FALSE) != readings_.battery.present) EnableWindow(box, readings_.battery.present);
    for (int i : order_) {
        std::wstring name, value, full; double share = 0; bool warning = false;
        describe(i, name, value, full, share, warning);
        parts.title(meter_[i], name + L" " + full); parts.tip(meter_[i], name + L" " + full); parts.redraw(meter_[i]);
    }
    parts.title(about_, readings_.battery.present ? L"Warnings come at 20% and at 10%" : L"This computer has no battery, so there is nothing to warn about"); parts.redraw(about_);
}
void SystemWindow::describe(int meter, std::wstring& name, std::wstring& value, std::wstring& full, double& share, bool& warning) const {
    const auto& r = readings_; auto percent = [](double part) { return number(static_cast<int>(part * 100 + .5)) + L"%"; };
    switch (meter) {
    case Cpu:
        name = L"Processor"; share = r.cpu < 0 ? 0 : r.cpu / 100; value = full = r.cpu < 0 ? L"\u2026" : percent(share); warning = r.cpu >= 90; return;
    case Memory:
        name = L"Memory"; share = r.memoryTotal ? static_cast<double>(r.memoryUsed) / r.memoryTotal : 0; value = r.memoryTotal ? percent(share) : L"\u2026";
        full = value + L", " + sizeText(static_cast<double>(r.memoryUsed)) + L" of " + sizeText(static_cast<double>(r.memoryTotal)); warning = share >= .9; return;
    case Network:
        name = L"Network"; value = r.received < 0 ? L"\u2026" : sizeText(r.received + std::max(0., r.sent)) + L"/s";
        full = r.received < 0 ? value : L"down " + sizeText(r.received) + L"/s, up " + sizeText(r.sent) + L"/s"; return;
    case Power: {
        const auto& b = r.battery;
        name = L"Battery"; value = b.percent < 0 ? L"Unknown" : number(b.percent) + L"%"; full = value;
        if (b.charging) full += L", charging"; else if (b.plugged) full += L", plugged in"; else if (b.secondsLeft >= 0) full += L", " + timeLeftText(b.secondsLeft);
        if (b.saver) full += L", saver on";
        share = b.percent < 0 ? 0 : b.percent / 100.0; warning = !b.plugged && b.percent >= 0 && b.percent <= 20; return;
    }
    default: {
        std::size_t index = meter - FirstDrive;
        if (index >= r.drives.size()) return;
        const auto& d = r.drives[index]; auto letter = d.root.substr(0, d.root.find(L':'));
        name = L"Drive " + letter; value = sizeText(static_cast<double>(d.free)) + L" free"; full = value + L" of " + sizeText(static_cast<double>(d.total));
        share = d.total ? 1.0 - static_cast<double>(d.free) / d.total : 0; warning = d.total && d.free < d.total / 10;
    }
    }
}
void SystemWindow::drawMeter(Canvas& c, int meter) const {
    std::wstring name, value, full; double share = 0; bool warning = false;
    describe(meter, name, value, full, share, warning);
    const Icon icons[] = {Icon::Gauge, Icon::Grid, Icon::Sync, Icon::Battery}; bool charging = meter == Power && readings_.battery.charging;
    COLORREF color = warning ? c.p.danger : c.accent();
    c.card(); c.icon(meter >= FirstDrive ? Icon::Save : icons[meter], 12, 11, 18, c.accent());
    c.text(charging ? L"Charging" : name, 38, 11, c.width - 6, Type::Small, c.muted());
    c.text(value, 12, 34, c.width - 6, Type::Large, warning ? c.p.danger : c.text());
    if (meter > Network) { c.bar(12, 74, c.width - 24, share, color); return; }
    // The newest reading is at the right. The network has no limit of its own, so its busiest moment fills the graph.
    auto h = history_[meter]; if (h.size() < 2) return;
    double most = 1; if (meter == Network) { most = 64 * 1024; for (double v : h) most = std::max(most, v); }
    for (auto& v : h) v /= most;
    double width = (c.width - 24.) * (h.size() - 1) / (remembered - 1);
    c.curve(h, c.width - 12 - width, 68, width, 15, color);
}
void SystemWindow::command(int id, int code) {
    if (code != BN_CLICKED) return;
    switch (id) {
    case Warn: options_.batteryWarnings = ui::Parts::on(warn_); changed_(); return;
    case Peeks: options_.chargerPeeks = ui::Parts::on(peeks_); changed_(); return;
    case InNotch: options_.inNotch = ui::Parts::on(inNotch_); changed_(); return;
    case TaskManager: {
        auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(window_, L"open", L"taskmgr.exe", nullptr, nullptr, SW_SHOWNORMAL));
        if (result <= 32) say(L"Windows did not open Task Manager.", true);
        return;
    }
    }
}
}
