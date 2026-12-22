#pragma once
#include "windows_util.h"
#include <cstdint>

namespace dayapp {
// Keeps Windows from sleeping, and optionally the screen on, for a while or until turned off.
// The request belongs to the thread that made it and ends with the program, so a crash never
// leaves the computer awake. Tests use a copy that changes nothing.
class KeepAwake {
    bool real_, on_ = false, screen_ = true;
    std::uint64_t until_ = 0; // GetTickCount64; zero: until turned off
    void apply() const {
        if (!real_) return;
        EXECUTION_STATE state = ES_CONTINUOUS;
        if (on_) state |= ES_SYSTEM_REQUIRED | (screen_ ? ES_DISPLAY_REQUIRED : 0);
        SetThreadExecutionState(state);
    }
public:
    explicit KeepAwake(bool real) : real_(real) {}
    ~KeepAwake() { stop(); }
    KeepAwake(const KeepAwake&) = delete;
    KeepAwake& operator=(const KeepAwake&) = delete;
    void start(std::uint64_t until, bool screen) {
        on_ = true; until_ = until; screen_ = screen;
        if (real_ && !SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED | (screen ? ES_DISPLAY_REQUIRED : 0))) {
            on_ = false; throw std::runtime_error("Windows did not allow Perch to keep the computer awake.");
        }
    }
    void stop() { if (on_) { on_ = false; apply(); } }
    // Ends the request once its time is over. Returns whether it is still on.
    bool check(std::uint64_t now) { if (on_ && until_ && now >= until_) stop(); return on_; }
    bool on() const { return on_; }
    bool screen() const { return screen_; }
    std::uint64_t until() const { return until_; }
};
}
