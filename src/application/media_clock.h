#pragma once
#include <algorithm>
#include <cstdint>
#include <string>

namespace dayapp {
// What Windows last reported about the video or audio another app is playing.
struct MediaSample {
    bool present = false, playing = false, video = false;
    std::wstring title, artist, album;
    std::int64_t positionMs = 0, durationMs = 0; // a zero duration is unknown, such as a live stream
    std::int64_t updated = 0;                    // UTC milliseconds when the position was true; zero means the app gives no time
    double rate = 1;
    bool canPrevious = false, canNext = false; // the app offers these buttons now, such as within a playlist
};
// What the notch can ask the app that plays to do.
enum class MediaCommand { Toggle, Previous, Next };
// Apps report a position only now and then, so the time in between is counted here. The wall clock
// is used once per report. After that only monotonic ticks count, because Perch may correct the clock.
class MediaClock {
    MediaSample now_;
    double anchor_ = 0;
    std::uint64_t anchorTick_ = 0, pausedAt_ = 0, keptUntil_ = 0;
    bool recent_ = false; // it played while Perch was looking
public:
    enum : int { keepPausedMs = 30000, keepCommandedMs = 600000 };
    // Media paused from the notch stays a while longer, so it can be played again from there.
    void keep(std::uint64_t ticks) { keptUntil_ = ticks + keepCommandedMs; }
    void update(const MediaSample& next, std::int64_t wallMs, std::uint64_t ticks) {
        if (!next.present) { now_ = {}; recent_ = false; keptUntil_ = 0; return; }
        bool moved = !now_.present || next.updated != now_.updated || next.positionMs != now_.positionMs;
        if (moved) {
            double age = next.playing && next.updated ? static_cast<double>(std::max<std::int64_t>(0, wallMs - next.updated)) : 0;
            anchor_ = next.positionMs + age * next.rate; anchorTick_ = ticks;
        } else if (next.playing != now_.playing || next.rate != now_.rate) {
            anchor_ = position(ticks); anchorTick_ = ticks; // some apps report a pause without a new position
        }
        if (next.playing) recent_ = true;
        else if (now_.playing) pausedAt_ = ticks;
        now_ = next;
    }
    // Paused media stays for a moment, then makes room for the rest.
    bool visible(std::uint64_t ticks) const { return now_.present && recent_ && (now_.playing || ticks - pausedAt_ < keepPausedMs || ticks < keptUntil_); }
    bool playing() const { return now_.playing; }
    bool video() const { return now_.video; }
    bool canPrevious() const { return now_.canPrevious; }
    bool canNext() const { return now_.canNext; }
    bool timed() const { return now_.updated != 0 && (now_.durationMs > 0 || now_.positionMs > 0); }
    const std::wstring& title() const { return now_.title; }
    const std::wstring& artist() const { return now_.artist; }
    const std::wstring& album() const { return now_.album; }
    std::int64_t durationMs() const { return now_.durationMs; }
    std::int64_t elapsedMs(std::uint64_t ticks) const { return static_cast<std::int64_t>(position(ticks)); }
private:
    double position(std::uint64_t ticks) const {
        double value = anchor_ + (now_.playing ? static_cast<double>(ticks - anchorTick_) * now_.rate : 0);
        if (now_.durationMs > 0) value = std::min(value, static_cast<double>(now_.durationMs));
        return std::max(0., value);
    }
};
}
