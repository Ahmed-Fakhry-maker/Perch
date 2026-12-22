// System readings and battery notices with made-up numbers, then one real reading, which only reads.
#include "../src/platform/system_reader.h"
#include "../src/platform/windows_util.h"
#include <iostream>

using namespace dayapp;
namespace {
int checks = 0;
void expect(bool condition, const char* message) { ++checks; if (!condition) throw std::runtime_error(message); }
Battery battery(int percent, bool plugged) { Battery b; b.present = true; b.percent = percent; b.plugged = plugged; b.charging = plugged && percent < 100; return b; }
void readings() {
    expect(cpuPercent(100, 300, 100, 150, 400, 200) == 75, "Kernel time includes idle time");
    expect(cpuPercent(100, 300, 100, 100, 300, 100) == 0, "Nothing happened");
    expect(cpuPercent(100, 300, 100, 90, 400, 200) == -1, "A counter that went back is not a reading");
    expect(cpuPercent(0, 0, 0, 500, 400, 100) == 0, "Never below zero");
    expect(perSecond(1000, 3000, 500) == 4000 && perSecond(3000, 1000, 500) == -1 && perSecond(1, 2, 0) == -1, "Bytes a second");
    expect(sizeText(0) == L"0 B" && sizeText(512) == L"512 B" && sizeText(1536) == L"1.5 KB" && sizeText(12.0 * 1024 * 1024) == L"12 MB", "Sizes");
    expect(sizeText(1024.0 * 1024 * 1024 * 1.3) == L"1.3 GB" && sizeText(-1) == L"\u2014" && sizeText(5.0 * 1024 * 1024 * 1024 * 1024 * 1024) == L"5120 TB", "Large sizes");
    expect(timeLeftText(-1).empty() && timeLeftText(29) == L"0 min left" && timeLeftText(45 * 60) == L"45 min left" && timeLeftText(3 * 3600 + 10 * 60) == L"3 h 10 min left", "Time left");
}
void notices() {
    using Event = BatteryWatch::Event;
    BatteryWatch w;
    expect(w.update(battery(50, false)) == Event::None, "Nothing to say at first");
    expect(w.update(battery(21, false)) == Event::None && w.update(battery(20, false)) == Event::Low, "Low at 20%");
    expect(w.update(battery(19, false)) == Event::None && w.update(battery(15, false)) == Event::None, "Once");
    expect(w.update(battery(10, false)) == Event::Critical && w.update(battery(5, false)) == Event::None, "Very low at 10%, once");
    expect(w.update(battery(5, true)) == Event::Plugged && w.update(battery(6, true)) == Event::None, "The charger is connected");
    expect(w.update(battery(30, false)) == Event::Unplugged && w.update(battery(20, false)) == Event::Low, "Unplugged above 20% warns again");
    expect(w.update(battery(19, true)) == Event::Plugged && w.update(battery(18, false)) == Event::Unplugged, "Unplugged on purpose at 18%");
    expect(w.update(battery(15, false)) == Event::None && w.update(battery(10, false)) == Event::Critical, "warns only at the next level");
    BatteryWatch start;
    expect(start.update(battery(15, false)) == Event::Low, "Opening Perch on a low battery warns once");
    expect(start.update(battery(14, false)) == Event::None, "and not again");
    BatteryWatch none; Battery desktop;
    expect(none.update(desktop) == Event::None && none.update(desktop) == Event::None, "A desktop has no battery to talk about");
    BatteryWatch unknown; Battery b = battery(-1, false);
    expect(unknown.update(b) == Event::None && unknown.update(battery(50, false)) == Event::None, "An unknown level says nothing");
}
void real() {
    SystemReader reader;
    auto first = reader.read(GetTickCount64());
    Sleep(250);
    auto second = reader.read(GetTickCount64());
    expect(first.cpu == -1 && second.cpu >= 0 && second.cpu <= 100, "Processor use after two readings");
    expect(second.memoryTotal > 0 && second.memoryUsed <= second.memoryTotal, "Memory");
    expect(second.received >= -1 && second.sent >= -1, "Network");
    for (const auto& d : second.drives) expect(d.total > 0 && d.free <= d.total && d.root.size() == 2, "Fixed drives");
    auto b = SystemReader::battery();
    expect(!b.present || (b.percent >= 0 && b.percent <= 100), "Battery");
}
}
int main() {
    try {
        readings(); notices(); real();
        std::cout << "PASS: " << checks << " system checks (readings, battery notices; one real reading that changes nothing).\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL after " << checks << " checks: " << e.what() << "\n";
        return 1;
    }
}
