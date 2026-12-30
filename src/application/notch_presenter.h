#pragma once
#include "focus_timer.h"
#include <iomanip>
#include <set>
#include <sstream>
#include <utility>
#include <vector>

namespace dayapp {
enum class NotchActivity { Idle, Prayer, Due, Stopwatch, Focus, Break, FocusPrompt, Done, Power, Audio, Video, MediaPaused, Shelved, Drop, Extra };
// Something a feature outside this list shows in the notch. Urgent ones follow a due task, running ones
// sit beside the stopwatch, and quiet ones appear only when nothing else is happening.
enum class ExtraLevel { Quiet, Running, Urgent };
enum class ExtraTint { Accent, Warning, Danger };
struct NotchExtra {
    int id = 0;   // the feature that answers a click
    int icon = 0; // ui::Icon
    ExtraLevel level = ExtraLevel::Quiet;
    ExtraTint tint = ExtraTint::Accent;
    std::wstring label, value; // value is the changing part, such as a time
    double progress = -1;
};
inline bool isMedia(NotchActivity a) { return a == NotchActivity::Audio || a == NotchActivity::Video || a == NotchActivity::MediaPaused; }
// Read-only facts. Task titles never enter this structure, so the collapsed notch cannot show one.
struct NotchSnapshot {
    int open = 0;
    bool showPrayer = false;
    std::wstring prayer;
    bool duePreview = false, doneFeedback = false;
    std::int64_t dueSeconds = 0;
    bool stopwatch = false;
    std::uint64_t stopwatchMs = 0;
    FocusPhase focus = FocusPhase::Idle;
    bool focusPaused = false;
    std::uint64_t focusRemainingMs = 0;
    double focusProgress = 0;
    bool power = false, powerRestart = false;
    std::int64_t powerSeconds = 0;
    bool media = false, mediaPlaying = false, mediaVideo = false, mediaTimed = false;
    std::wstring mediaTitle; // of the video or audio another app plays
    std::int64_t mediaElapsedMs = 0, mediaDurationMs = 0;
    bool mediaCanPrevious = false, mediaCanNext = false;
    std::wstring mediaArtist, mediaAlbum;
    std::wstring mediaLine; // the lyric being sung, which the closed notch shows instead of the title
    int shelved = 0; // files just dropped on the notch, shown for a moment
    std::vector<NotchExtra> extras; // the first of each level wins
    enum Privacy { Microphone = 1, Camera = 2 };
    int privacy = 0; // apps using the microphone or camera now, shown as a small dot
    int bird = 0;    // the mood of Perch's bird on the closed notch (BirdMood); 0 when it is off
    int dockBird = 0; // the same, while the bird sits on the dock instead
};
struct NotchView {
    NotchActivity activity;
    std::wstring label, value; // value is the changing part, drawn with stable digits
    double progress;
    int extra = 0, icon = 0; // for NotchActivity::Extra
    ExtraTint tint = ExtraTint::Accent;
    NotchView(NotchActivity a = NotchActivity::Idle, std::wstring l = {}, std::wstring v = {}, double p = -1)
        : activity(a), label(std::move(l)), value(std::move(v)), progress(p) {}
    explicit NotchView(const NotchExtra& e) : NotchView(NotchActivity::Extra, e.label, e.value, e.progress) { extra = e.id; icon = e.icon; tint = e.tint; }
    bool operator==(const NotchView& o) const {
        return activity == o.activity && label == o.label && value == o.value && progress == o.progress && extra == o.extra && icon == o.icon && tint == o.tint;
    }
};
inline const NotchExtra* firstExtra(const NotchSnapshot& s, ExtraLevel level) {
    for (const auto& e : s.extras) if (e.level == level && e.id) return &e;
    return nullptr;
}
inline std::wstring minutesSeconds(std::uint64_t seconds) {
    std::wostringstream text;
    text << std::setfill(L'0');
    if (seconds >= 3600) text << seconds / 3600 << L':' << std::setw(2) << seconds / 60 % 60;
    else text << std::setw(2) << seconds / 60;
    text << L':' << std::setw(2) << seconds % 60;
    return text.str();
}
inline std::wstring powerText(const NotchSnapshot& s) {
    if (s.powerSeconds <= 60) return minutesSeconds(static_cast<std::uint64_t>(std::max<std::int64_t>(0, s.powerSeconds)));
    auto minutes = (s.powerSeconds + 59) / 60;
    if (minutes < 60) return L"in " + std::to_wstring(minutes) + L" min";
    return minutes < 1440 ? L"in " + std::to_wstring(minutes / 60) + L" h" : L"in " + std::to_wstring(minutes / 1440) + L" d";
}
inline NotchActivity mediaActivity(const NotchSnapshot& s) {
    return !s.mediaPlaying ? NotchActivity::MediaPaused : s.mediaVideo ? NotchActivity::Video : NotchActivity::Audio;
}
inline std::wstring mediaTime(const NotchSnapshot& s) {
    if (!s.mediaTimed) return {};
    auto text = minutesSeconds(static_cast<std::uint64_t>(s.mediaElapsedMs / 1000));
    return s.mediaDurationMs ? text + L" / " + minutesSeconds(static_cast<std::uint64_t>(s.mediaDurationMs / 1000)) : text;
}
inline NotchView describeActivity(NotchActivity activity, const NotchSnapshot& s) {
    auto focusTime = minutesSeconds((s.focusRemainingMs + 999) / 1000);
    switch (activity) {
    case NotchActivity::Power: return {activity, s.powerRestart ? L"Restart" : L"Shutdown", powerText(s)};
    case NotchActivity::Due: return {activity, L"Due in " + std::to_wstring(std::max<std::int64_t>(1, (s.dueSeconds + 59) / 60)) + L" min"};
    case NotchActivity::Done: return {activity, L"Done"};
    case NotchActivity::Shelved: return {activity, s.shelved == 1 ? L"Added to the shelf" : std::to_wstring(s.shelved) + L" added to the shelf"};
    case NotchActivity::Drop: return {activity, L"Drop to keep on the shelf"};
    case NotchActivity::Focus: return {activity, s.focusPaused ? L"Paused" : L"Focus", focusTime, s.focusProgress};
    case NotchActivity::Break: return {activity, s.focusPaused ? L"Paused" : L"Break", focusTime, s.focusProgress};
    case NotchActivity::FocusPrompt: return {activity, s.focus == FocusPhase::BreakPrompt ? L"Take a break?" : L"Ready to focus?"};
    case NotchActivity::Stopwatch: return {activity, L"Stopwatch", minutesSeconds(s.stopwatchMs / 1000)};
    case NotchActivity::Audio: case NotchActivity::Video: case NotchActivity::MediaPaused: return {activity, s.mediaTitle, mediaTime(s)};
    case NotchActivity::Prayer: return {activity, s.prayer};
    case NotchActivity::Extra: for (auto level : {ExtraLevel::Urgent, ExtraLevel::Running, ExtraLevel::Quiet}) if (auto e = firstExtra(s, level)) return NotchView(*e); break;
    case NotchActivity::Idle: break;
    }
    return {NotchActivity::Idle, s.open ? std::to_wstring(s.open) + L" open" : L"All done"};
}
// When activities overlap the most urgent one wins; the rest stay in the expanded view.
inline NotchView presentNotch(const NotchSnapshot& s) {
    const NotchExtra* extra = nullptr;
    auto choose = [&] {
        if (s.power && s.powerSeconds <= 60) return NotchActivity::Power;
        if (s.duePreview) return NotchActivity::Due;
        if (s.doneFeedback) return NotchActivity::Done;
        if ((extra = firstExtra(s, ExtraLevel::Urgent)) != nullptr) return NotchActivity::Extra;
        if (s.shelved > 0) return NotchActivity::Shelved;
        if (s.focus == FocusPhase::Focus) return NotchActivity::Focus;
        if (s.focus == FocusPhase::Break) return NotchActivity::Break;
        if (s.focus != FocusPhase::Idle) return NotchActivity::FocusPrompt;
        if (s.stopwatch) return NotchActivity::Stopwatch;
        if ((extra = firstExtra(s, ExtraLevel::Running)) != nullptr) return NotchActivity::Extra;
        if (s.media) return mediaActivity(s);
        if (s.power) return NotchActivity::Power;
        if (s.showPrayer && !s.prayer.empty()) return NotchActivity::Prayer;
        if ((extra = firstExtra(s, ExtraLevel::Quiet)) != nullptr) return NotchActivity::Extra;
        return NotchActivity::Idle;
    };
    auto activity = choose();
    return extra ? NotchView(*extra) : describeActivity(activity, s);
}
// Another window that sits above the notch in the z-order. Windows that come and go by themselves,
// such as menus and tooltips, or that cannot be clicked, never push the notch down.
struct ScreenArea { long left = 0, top = 0, right = 0, bottom = 0; };
struct WindowAbove {
    bool visible = false, ours = false, cloaked = false, clickThrough = false, transient = false;
    ScreenArea bounds;
};
inline bool coversNotch(const WindowAbove& w, const ScreenArea& notch) {
    if (!w.visible || w.ours || w.cloaked || w.clickThrough || w.transient) return false;
    return w.bounds.left < notch.right && notch.left < w.bounds.right && w.bounds.top < notch.bottom && notch.top < w.bounds.bottom;
}
// Pressing the key over the closed notch makes it see-through. It stays so after the key is released, until
// the pointer leaves, so the click underneath can be a plain one.
class SeeThrough {
    bool on_ = false;
public:
    bool update(bool pointerOver, bool pressed) { return on_ = pointerOver && (on_ || pressed); }
};
// Announces each task and due time once, when it enters its final five minutes.
class DuePreview {
    std::set<std::pair<TaskId, std::int64_t>> shown_;
    std::uint64_t until_ = 0;
    TaskId task_ = 0;
    std::int64_t due_ = 0;
public:
    enum : int { window = 300, duration = 3000 };
    bool update(TaskId task, std::int64_t due, std::int64_t now, std::uint64_t ticks) {
        bool upcoming = task && due > now && due - now <= window;
        if (upcoming && shown_.insert({task, due}).second) { task_ = task; due_ = due; until_ = ticks + duration; }
        return upcoming && ticks < until_ && task == task_ && due == due_;
    }
};
}
