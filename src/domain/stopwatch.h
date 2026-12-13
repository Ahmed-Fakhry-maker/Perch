#pragma once
#include <cstdint>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

namespace dayapp {
// The caller supplies monotonic milliseconds, never calendar time.
class Stopwatch {
    bool running_ = false;
    std::uint64_t accumulated_ = 0, started_ = 0;
    std::vector<std::uint64_t> splits_;
public:
    static constexpr std::size_t maxLaps = 1000;
    bool running() const { return running_; }
    std::uint64_t elapsed(std::uint64_t now) const {
        return accumulated_ + (running_ && now >= started_ ? now - started_ : 0);
    }
    void start(std::uint64_t now) {
        if (!running_) { started_ = now; running_ = true; }
    }
    void pause(std::uint64_t now) {
        accumulated_ = elapsed(now); running_ = false;
    }
    void reset() { running_ = false; accumulated_ = started_ = 0; splits_.clear(); }
    bool lap(std::uint64_t now) {
        if (!running_ || splits_.size() >= maxLaps) return false;
        splits_.push_back(elapsed(now)); return true;
    }
    const std::vector<std::uint64_t>& splits() const { return splits_; }
    std::uint64_t lapTime(std::size_t index) const {
        return splits_.at(index) - (index ? splits_[index-1] : 0);
    }
    std::uint64_t currentLap(std::uint64_t now) const {
        return elapsed(now) - (splits_.empty() ? 0 : splits_.back());
    }
};
inline std::wstring stopwatchTime(std::uint64_t milliseconds) {
    std::wostringstream text;
    text << std::setfill(L'0') << std::setw(2) << milliseconds / 3600000 << L':'
         << std::setw(2) << milliseconds / 60000 % 60 << L':'
         << std::setw(2) << milliseconds / 1000 % 60 << L'.'
         << std::setw(2) << milliseconds / 10 % 100;
    return text.str();
}
}
