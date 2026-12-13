#pragma once
#include "windows_util.h"
#include <cstdint>
#include <memory>
#include <functional>

namespace dayapp {
enum class ClockSync { Scheduled, Refresh, ForceWindows };
enum class ComputerClockStatus { NotChecked, Matched, Corrected, PermissionRequired, Cancelled, Failed };
struct ComputerClockResult {
    ComputerClockStatus status=ComputerClockStatus::NotChecked;
    DWORD error=ERROR_SUCCESS;
};
struct GoogleClockReading {
    std::int64_t utcMilliseconds=0;
    std::uint64_t sampleAgeMilliseconds=0;
    bool synchronized=false,syncing=false,httpsFallback=false;
    bool forceWindows=false;
    std::wstring error;
    ComputerClockResult computerClock;
};
// The setter is injected so correction decisions can be tested without changing Windows.
ComputerClockResult correctComputerClock(const GoogleClockReading& reading,std::int64_t computerMilliseconds,
    const std::function<DWORD(std::int64_t)>& setUtc,
    const std::function<DWORD()>& requestElevation={});
// An unauthenticated sample that would move the clock by more than five minutes needs HTTPS agreement.
inline bool needsSecureConfirmation(std::int64_t sampleMilliseconds,std::int64_t computerMilliseconds) {
    auto difference=sampleMilliseconds-computerMilliseconds;return difference>300000||difference< -300000;
}
inline bool timesAgree(std::int64_t first,std::int64_t second) {
    auto difference=first-second;return difference<=10000&&difference>=-10000;
}
constexpr wchar_t clockHelperSwitch[]=L"--sync-windows-clock";
DWORD runClockHelper();
class GoogleClock {
    struct State;
    std::shared_ptr<State> state_;
public:
    explicit GoogleClock(bool correctWindowsTime=false);
    ~GoogleClock();
    void sync(ClockSync mode=ClockSync::Scheduled);
    GoogleClockReading read()const;
};
}
