#pragma once
#include "../domain/task.h"
#include <algorithm>
#include <cstdint>
#include <string>

namespace dayapp {
struct FocusDay { int sessions = 0, minutes = 0; };
class FocusStatistics {
public:
    virtual ~FocusStatistics() = default;
    virtual FocusDay focusDay(const std::wstring& day) = 0;
    virtual void creditFocus(const std::wstring& day, int minutes) = 0;
};
struct FocusDurations {
    int focus = 25, rest = 5, longRest = 15; // minutes
    static int clamp(int value) { return std::max(1, std::min(120, value)); }
};
enum class FocusPhase { Idle, Focus, BreakPrompt, Break, NextPrompt };
enum class FocusEvent { None, FocusFinished, BreakFinished, Interrupted };

// One interval timer. Callers supply monotonic milliseconds, so clock changes and
// repainting cannot affect it. Every phase change waits for a choice.
class FocusTimer {
    FocusPhase phase_ = FocusPhase::Idle;
    FocusDurations durations_;
    TaskId task_ = 0;
    std::wstring title_;
    bool paused_ = false;
    int completed_ = 0; // in the current cycle of four
    std::uint64_t started_ = 0, elapsed_ = 0, lastTick_ = 0;

    void begin(FocusPhase phase, std::uint64_t now) {
        phase_ = phase; paused_ = false; started_ = lastTick_ = now; elapsed_ = 0;
    }
    std::uint64_t elapsed(std::uint64_t now) const {
        return elapsed_ + (!paused_ && now > started_ ? now - started_ : 0);
    }
    void finishBreak() {
        if (completed_ >= cycle) completed_ = 0;
        phase_ = FocusPhase::NextPrompt;
    }
public:
    enum : int { cycle = 4 };
    // A longer silence means the computer slept, even if Windows never said so.
    enum : std::uint64_t { maximumGap = 15000 };

    FocusPhase phase() const { return phase_; }
    bool active() const { return phase_ != FocusPhase::Idle; }
    bool timing() const { return phase_ == FocusPhase::Focus || phase_ == FocusPhase::Break; }
    bool paused() const { return paused_; }
    TaskId task() const { return task_; }
    const std::wstring& title() const { return title_; }
    void rename(const std::wstring& title) { title_ = title; }
    const FocusDurations& durations() const { return durations_; }
    int completedInCycle() const { return completed_; }
    // One-based session number to display during the current interval.
    int session() const { return phase_ == FocusPhase::Focus ? completed_ + 1 : std::max(1, completed_); }
    bool longBreakNext() const { return (phase_ == FocusPhase::Focus ? completed_ + 1 : completed_) >= cycle; }
    int restMinutes() const { return longBreakNext() ? durations_.longRest : durations_.rest; }
    std::uint64_t total() const {
        int minutes = phase_ == FocusPhase::Focus ? durations_.focus : phase_ == FocusPhase::Break ? restMinutes() : 0;
        return static_cast<std::uint64_t>(minutes) * 60000;
    }
    std::uint64_t remaining(std::uint64_t now) const {
        auto used = elapsed(now);
        return used >= total() ? 0 : total() - used;
    }
    double progress(std::uint64_t now) const {
        return total() ? std::min(1.0, static_cast<double>(elapsed(now)) / static_cast<double>(total())) : 0;
    }
    void start(TaskId task, const std::wstring& title, FocusDurations durations, std::uint64_t now) {
        durations_ = {FocusDurations::clamp(durations.focus), FocusDurations::clamp(durations.rest), FocusDurations::clamp(durations.longRest)};
        task_ = task; title_ = title; completed_ = 0;
        begin(FocusPhase::Focus, now);
    }
    void pause(std::uint64_t now) {
        if (timing() && !paused_) { elapsed_ = elapsed(now); paused_ = true; }
    }
    void resume(std::uint64_t now) {
        if (timing() && paused_) { started_ = lastTick_ = now; paused_ = false; }
    }
    // Skipping focus earns nothing. Skipping a break moves to the next session.
    void skip() {
        if (phase_ == FocusPhase::Focus) phase_ = FocusPhase::NextPrompt;
        else if (phase_ == FocusPhase::Break || phase_ == FocusPhase::BreakPrompt) finishBreak();
        paused_ = false;
    }
    void startBreak(std::uint64_t now) { if (phase_ == FocusPhase::BreakPrompt) begin(FocusPhase::Break, now); }
    void startNext(std::uint64_t now) { if (phase_ == FocusPhase::NextPrompt) begin(FocusPhase::Focus, now); }
    void end() { phase_ = FocusPhase::Idle; paused_ = false; task_ = 0; title_.clear(); completed_ = 0; }
    FocusEvent tick(std::uint64_t now) {
        if (!timing() || paused_) return FocusEvent::None;
        if (now > lastTick_ + maximumGap) { pause(lastTick_); return FocusEvent::Interrupted; }
        lastTick_ = now;
        if (remaining(now)) return FocusEvent::None;
        if (phase_ == FocusPhase::Focus) { ++completed_; phase_ = FocusPhase::BreakPrompt; return FocusEvent::FocusFinished; }
        finishBreak();
        return FocusEvent::BreakFinished;
    }
};
}
