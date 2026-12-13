#pragma once
#include <cstdint>
#include <stdexcept>

namespace dayapp {
enum class PowerAction { Shutdown, Restart };
enum class PowerTick { None, Missed, HandedToWindows };

class PowerGateway {
public:
    virtual ~PowerGateway() = default;
    virtual void prepare() = 0;
    virtual void release() noexcept = 0;
    virtual void start(PowerAction action) = 0;
};

// Session-only, one-shot scheduling. Wait silently in-app until execution.
class PowerSchedule {
    PowerGateway& gateway_;
    std::int64_t due_ = 0;
    PowerAction action_ = PowerAction::Shutdown;
    bool countdown_ = false;
    std::uint32_t countdownStarted_ = 0, countdownDuration_ = 0;
    void clear() noexcept { due_=0; countdown_=false; gateway_.release(); }
    PowerTick execute() {
        try { gateway_.start(action_); }
        catch(...) { clear(); throw; }
        clear();return PowerTick::HandedToWindows;
    }
public:
    explicit PowerSchedule(PowerGateway& gateway) : gateway_(gateway) {}
    PowerSchedule(const PowerSchedule&) = delete;
    PowerSchedule& operator=(const PowerSchedule&) = delete;
    bool active() const { return due_!=0; }
    bool countingDown() const { return countdown_; }
    std::int64_t due() const { return due_; }
    PowerAction action() const { return action_; }
    void schedule(PowerAction action, std::int64_t due, std::int64_t now) {
        if(active())throw std::invalid_argument("Cancel the current power schedule before setting another.");
        if(due<=0||due<=now)throw std::invalid_argument("Choose a date and time in the future.");
        gateway_.prepare();
        action_=action; due_=due;
    }
    // Discard missed schedules before the final in-app countdown starts.
    PowerTick tick(std::int64_t now,std::uint32_t uptimeMilliseconds) {
        if(!active())return PowerTick::None;
        if(countdown_) {
            // Preserve the final elapsed-time countdown across clock changes,
            // while leaving Windows untouched and cancellation available.
            if(static_cast<std::uint32_t>(uptimeMilliseconds-countdownStarted_)>=countdownDuration_) {
                return execute();
            }
            return PowerTick::None;
        }
        if(now>due_) { clear(); return PowerTick::Missed; }
        if(now==due_)return execute();
        if(due_-now<=60) {
            countdownStarted_=uptimeMilliseconds;
            countdownDuration_=static_cast<std::uint32_t>(due_-now)*1000;
            countdown_=true;
        }
        return PowerTick::None;
    }
    void cancel() {
        if(!active())return;
        clear();
    }
};
}
