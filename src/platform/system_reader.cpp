#include <winsock2.h>
#include <ws2ipdef.h> // before iphlpapi.h, which then declares GetIfTable2
#include <iphlpapi.h>
#include "system_reader.h"
#include "windows_util.h"

namespace dayapp {
namespace {
std::uint64_t ticks(const FILETIME& t) { return static_cast<std::uint64_t>(t.dwHighDateTime) << 32 | t.dwLowDateTime; }
}
Battery SystemReader::battery() {
    Battery b; SYSTEM_POWER_STATUS s{};
    if (!GetSystemPowerStatus(&s)) return b;
    b.present = s.BatteryFlag != 128 && s.BatteryFlag != 255 && s.BatteryLifePercent <= 100;
    b.plugged = s.ACLineStatus == 1;
    b.charging = (s.BatteryFlag & 8) != 0;
    b.saver = s.SystemStatusFlag == 1;
    b.percent = s.BatteryLifePercent <= 100 ? s.BatteryLifePercent : -1;
    b.secondsLeft = s.BatteryLifeTime != static_cast<DWORD>(-1) && !b.plugged ? static_cast<int>(s.BatteryLifeTime) : -1;
    return b;
}
Readings SystemReader::read(std::uint64_t now) {
    Readings r;
    FILETIME idle{}, kernel{}, user{};
    if (GetSystemTimes(&idle, &kernel, &user)) {
        if (haveCpu_) r.cpu = cpuPercent(idle_, kernel_, user_, ticks(idle), ticks(kernel), ticks(user));
        idle_ = ticks(idle); kernel_ = ticks(kernel); user_ = ticks(user); haveCpu_ = true;
    }
    MEMORYSTATUSEX memory{}; memory.dwLength = sizeof(memory);
    if (GlobalMemoryStatusEx(&memory)) { r.memoryTotal = memory.ullTotalPhys; r.memoryUsed = memory.ullTotalPhys - memory.ullAvailPhys; }
    // Physical adapters that are up. Virtual switches would count the same bytes twice.
    MIB_IF_TABLE2* table = nullptr;
    if (GetIfTable2(&table) == NO_ERROR && table) {
        std::uint64_t received = 0, sent = 0;
        for (ULONG i = 0; i < table->NumEntries; ++i) {
            const auto& row = table->Table[i];
            if (row.Type == IF_TYPE_SOFTWARE_LOOPBACK || !row.InterfaceAndOperStatusFlags.HardwareInterface || row.OperStatus != IfOperStatusUp) continue;
            received += row.InOctets; sent += row.OutOctets;
        }
        FreeMibTable(table);
        if (haveNetwork_ && now > networkAt_) { r.received = perSecond(received_, received, now - networkAt_); r.sent = perSecond(sent_, sent, now - networkAt_); }
        received_ = received; sent_ = sent; networkAt_ = now; haveNetwork_ = true;
    }
    // Fixed drives only: removable and network drives can be slow to answer or wake up.
    if (!drivesAt_ || now - drivesAt_ >= 30000) {
        drives_.clear(); drivesAt_ = now;
        DWORD mask = GetLogicalDrives();
        for (int letter = 0; letter < 26; ++letter) {
            if (!(mask & (1u << letter))) continue;
            std::wstring root = std::wstring(1, static_cast<wchar_t>(L'A' + letter)) + L":\\";
            if (GetDriveTypeW(root.c_str()) != DRIVE_FIXED) continue;
            ULARGE_INTEGER free{}, total{};
            if (GetDiskFreeSpaceExW(root.c_str(), &free, &total, nullptr) && total.QuadPart) drives_.push_back({root.substr(0, 2), free.QuadPart, total.QuadPart});
        }
    }
    r.drives = drives_;
    r.battery = battery();
    return r;
}
}
