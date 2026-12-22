#pragma once
#include "../domain/system_readings.h"

namespace dayapp {
// Reads CPU, memory, network, fixed drives and the battery from Windows. It only reads.
class SystemReader {
    std::uint64_t idle_ = 0, kernel_ = 0, user_ = 0, received_ = 0, sent_ = 0, networkAt_ = 0, drivesAt_ = 0;
    bool haveCpu_ = false, haveNetwork_ = false;
    std::vector<Drive> drives_;
public:
    Readings read(std::uint64_t now); // now: GetTickCount64
    static Battery battery();
};
}
