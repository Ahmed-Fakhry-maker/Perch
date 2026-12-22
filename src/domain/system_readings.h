#pragma once
#include <algorithm>
#include <cstdint>
#include <cwchar>
#include <string>
#include <vector>

namespace dayapp {
// What the computer is doing, read once a second while someone is looking. Reading changes nothing.
struct Battery {
    bool present = false, charging = false, plugged = false, saver = false;
    int percent = -1;      // -1 when Windows does not know
    int secondsLeft = -1;  // on battery, when Windows can tell
};
struct Drive { std::wstring root; std::uint64_t free = 0, total = 0; };
struct Readings {
    double cpu = -1;                 // percent of all processors, -1 until two samples
    std::uint64_t memoryUsed = 0, memoryTotal = 0;
    double received = -1, sent = -1; // bytes a second, -1 until two samples
    std::vector<Drive> drives;
    Battery battery;
};
// Percent busy from two GetSystemTimes samples. Kernel time includes idle time.
inline double cpuPercent(std::uint64_t idle0, std::uint64_t kernel0, std::uint64_t user0, std::uint64_t idle1, std::uint64_t kernel1, std::uint64_t user1) {
    if (idle1 < idle0 || kernel1 < kernel0 || user1 < user0) return -1;
    auto idle = idle1 - idle0, total = (kernel1 - kernel0) + (user1 - user0);
    if (!total) return 0;
    double busy = 100.0 * static_cast<double>(total - std::min(idle, total)) / static_cast<double>(total);
    return busy < 0 ? 0 : busy > 100 ? 100 : busy;
}
// Bytes a second between two counter readings. A counter that went back (an adapter reset) gives -1.
inline double perSecond(std::uint64_t before, std::uint64_t after, std::uint64_t milliseconds) {
    if (after < before || !milliseconds) return -1;
    return static_cast<double>(after - before) * 1000.0 / static_cast<double>(milliseconds);
}
// 0 B, 512 B, 1.5 KB, 12 MB, 1.2 GB, 3.4 TB, using 1024 like File Explorer.
inline std::wstring sizeText(double bytes) {
    if (bytes < 0) return L"\u2014";
    const wchar_t* units[] = {L"B", L"KB", L"MB", L"GB", L"TB"};
    int unit = 0;
    while (bytes >= 1024 && unit < 4) { bytes /= 1024; ++unit; }
    wchar_t text[32]{};
    swprintf(text, 32, unit == 0 || bytes >= 10 ? L"%.0f %ls" : L"%.1f %ls", bytes, units[unit]);
    return text;
}
inline std::wstring timeLeftText(int seconds) {
    if (seconds < 0) return L"";
    int minutes = (seconds + 30) / 60;
    if (minutes < 60) return std::to_wstring(minutes) + L" min left";
    return std::to_wstring(minutes / 60) + L" h " + std::to_wstring(minutes % 60) + L" min left";
}
// Decides when to say something about the battery: once at each warning level while it runs
// down, and briefly when the charger is connected or removed. Plugging in starts the warnings
// again. Unplugging below a level counts that level as told: it was done on purpose.
class BatteryWatch {
    bool known_ = false, plugged_ = false;
    int warned_ = 101; // the lowest level already told during this discharge
    int levelAbove(int percent) const { return percent <= critical ? critical : percent <= low ? low : 101; }
public:
    enum class Event { None, Plugged, Unplugged, Low, Critical };
    int low = 20, critical = 10;
    Event update(const Battery& b) {
        if (!b.present || b.percent < 0) { known_ = false; return Event::None; }
        if (!known_) { known_ = true; plugged_ = b.plugged; warned_ = 101; }
        else if (b.plugged != plugged_) {
            plugged_ = b.plugged;
            warned_ = b.plugged ? 101 : levelAbove(b.percent);
            return b.plugged ? Event::Plugged : Event::Unplugged;
        }
        if (b.plugged) return Event::None;
        if (b.percent <= critical && warned_ > critical) { warned_ = critical; return Event::Critical; }
        if (b.percent <= low && warned_ > low) { warned_ = low; return Event::Low; }
        return Event::None;
    }
};
}
