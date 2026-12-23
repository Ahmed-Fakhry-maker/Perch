#include "companions.h"
#include "card_stack.h"
#include "timers_window.h"
#include "../domain/week.h"
#include "theme.h"

namespace dayapp {
namespace {
enum Feature { OpenTimers = 800, OpenWater, ToggleAwake, ShowWeek, ToggleWater = static_cast<int>(ExtraSetting::Water) };
constexpr std::uint64_t flashLength = 8000;
int localMinutes() { SYSTEMTIME t{}; GetLocalTime(&t); return t.wHour * 60 + t.wMinute; }
int localDay() { SYSTEMTIME t{}; GetLocalTime(&t); return civil::gregorianDay({t.wYear, t.wMonth, t.wDay}); }
// The water reminder waits while nobody is at the computer.
bool present() {
    LASTINPUTINFO input{}; input.cbSize = sizeof(input);
    return !GetLastInputInfo(&input) || GetTickCount() - input.dwTime < 5 * 60000;
}
class TimersCompanion : public Companion {
    TimersState state_;
    TimersWindow window_;
    WaterWindow water_;
    AwakeWindow awake_;
    std::wstring flashName_;
    std::uint64_t flashUntil_ = 0;
public:
    explicit TimersCompanion(CompanionContext& context)
        : Companion(context), state_(context.options.controlSystem), window_(state_, [this] { changed(); }), water_(state_, [this] { changed(); }), awake_(state_, [this] { changed(); }) {}
    void start() override {
        state_.timers = Countdowns::load(context_.store.text(L"Timers"));
        state_.water = WaterReminder::load(context_.store.text(L"Water"));
        auto now = utcNowMs();
        // Timers that ended while Perch was closed are told once, together.
        auto missed = state_.timers.finished(now);
        if (!missed.empty()) {
            std::wstring names;
            for (const auto& t : missed) names += (names.empty() ? L"" : L", ") + t.name;
            Card card; card.key = L"timers:missed"; card.heading = L"Timers"; card.title = missed.size() == 1 ? names + L" ended" : L"Timers ended";
            card.body = (missed.size() == 1 ? L"It ended while Perch was closed." : names + L" ended while Perch was closed.");
            card.actions = {L"OK"};
            context_.host.extrasCards().show(std::move(card));
            save();
        }
        if (state_.water.on && (!state_.water.next || state_.water.next < now / 1000 - 12 * 3600)) state_.water.start(now / 1000);
    }
    void changed() { save(); context_.host.extrasChanged(); }
    void save() {
        context_.store.set(L"Timers", state_.timers.save());
        context_.store.set(L"Water", state_.water.save());
    }
    void features(std::vector<NotchFeature>& list) const override {
        auto now = utcNowMs(); auto next = state_.timers.soonest(now);
        list.push_back(feature(OpenTimers, ui::Icon::Hourglass, NotchCategory::Day, L"Timers",
            L"timer countdown alarm egg tea kitchen minutes count down \u0645\u0624\u0642\u062A \u0639\u062F \u062A\u0646\u0627\u0632\u0644\u064A \u0645\u0646\u0628\u0647",
            next ? next->name + L" " + countdownText(next->remaining(now)) : L"None running").tile(2, L"Timers", true, next != nullptr));
        list.push_back(feature(OpenWater, ui::Icon::Water, NotchCategory::Day, L"Water reminders",
            L"drink hydrate hydration glass glasses health \u0645\u0627\u0621 \u0634\u0631\u0628 \u062A\u0630\u0643\u064A\u0631", state_.water.on ? number(state_.water.count(localDay())) + L" of " + number(state_.water.goal) : L"Off").tile(6, L"Water", true));
        list.push_back(feature(ToggleWater, ui::Icon::Water, NotchCategory::Settings, L"Drink water reminders", L"hydrate glass cards \u0645\u0627\u0621", onOff(state_.water.on)));
        list.push_back(feature(ToggleAwake, ui::Icon::Awake, NotchCategory::Pc, L"Keep awake",
            L"caffeine coffee insomnia stay awake no sleep prevent sleep screen on presentation \u0645\u0646\u0639 \u0627\u0644\u0646\u0648\u0645 \u0627\u0644\u0634\u0627\u0634\u0629",
            onOff(state_.awake.on())).tile(6, L"Awake", true, state_.awake.on()));
        list.push_back(feature(ShowWeek, ui::Icon::Week, NotchCategory::Day, L"Week number",
            L"iso calendar week number kw day of the year date today رقم الأسبوع", weekState()));
    }
    static std::wstring weekState() { auto week = civil::isoWeek(localDay()); return L"Week " + number(week.week); }
    void showWeek() {
        SYSTEMTIME t{}; GetLocalTime(&t);
        int day = localDay();
        auto week = civil::isoWeek(day);
        static const wchar_t* weekdays[] = {L"Sunday", L"Monday", L"Tuesday", L"Wednesday", L"Thursday", L"Friday", L"Saturday"};
        std::wstring text = std::wstring(weekdays[civil::weekday(day)]) + L", week " + number(week.week) +
            (week.year != t.wYear ? L" of " + number(week.year) : L"") + L". Day " + number(civil::dayOfYear(day)) + L" of " + number(civil::daysInYear(t.wYear)) + L".";
        context_.host.extrasNotice(text, false);
    }
    bool run(int id) override {
        switch (id) {
        case ShowWeek: showWeek(); return true;
        case OpenTimers: context_.show(window_, OpenTimers); return true;
        case ToggleWater:
            state_.water.on = !state_.water.on; if (state_.water.on) state_.water.start(utcNowMs() / 1000);
            changed(); water_.update();
            context_.host.extrasNotice(state_.water.on ? L"Perch reminds you to drink water." : L"No more reminders to drink water.", false); return true;
        case OpenWater: context_.show(water_, OpenWater); return true;
        case ToggleAwake: context_.show(awake_, ToggleAwake); return true;
        }
        return false;
    }
    void announce(const Countdown& done) {
        flashName_ = done.name; flashUntil_ = GetTickCount64() + flashLength;
        Card card; card.key = L"timer:" + number(done.id) + L":" + number(done.ends); card.heading = L"Timer"; card.urgent = true;
        card.title = done.name + L" is done"; card.body = durationName(done.duration) + L" timer"; card.actions = {L"OK", L"Again"};
        auto name = done.name; auto duration = done.duration;
        card.chosen = [this, name, duration](int action) {
            if (action != 1) return;
            try { state_.timers.add(name, duration, utcNowMs()); save(); context_.host.extrasChanged(); }
            catch (const std::exception& error) { context_.host.extrasNotice(fromUtf8(error.what()), true); }
        };
        context_.host.extrasCards().show(std::move(card));
    }
    void remindWater(std::int64_t now) {
        auto& cards = context_.host.extrasCards();
        if (cards.contains(L"water")) return;
        state_.water.today(localDay());
        Card card; card.key = L"water"; card.heading = L"Water"; card.title = L"Time for some water";
        card.body = number(state_.water.glasses) + L" of " + number(state_.water.goal) + L" glasses so far today.";
        card.actions = {L"Drank a glass", L"In 15 minutes"};
        card.chosen = [this](int action) {
            auto at = utcNowMs() / 1000;
            if (action == 0) state_.water.drank(at, localDay()); else state_.water.later(at);
            save(); water_.update();
        };
        if (cards.show(std::move(card))) { state_.water.later(now); save(); }
    }
    void tick() override {
        auto now = utcNowMs();
        auto done = state_.timers.finished(now);
        for (const auto& t : done) announce(t);
        if (!done.empty()) { save(); context_.host.extrasChanged(); }
        if (state_.water.due(now / 1000, localMinutes()) && present()) remindWater(now / 1000);
        bool awake = state_.awake.on();
        if (awake != state_.awake.check(GetTickCount64())) context_.host.extrasChanged();
        if (window_.visible()) window_.update();
        if (water_.visible()) water_.update();
        if (awake_.visible()) awake_.update();
    }
    void snapshot(NotchSnapshot& s) override {
        auto ticks = GetTickCount64();
        if (ticks < flashUntil_) {
            NotchExtra e; e.id = OpenTimers; e.icon = static_cast<int>(ui::Icon::Hourglass); e.level = ExtraLevel::Urgent; e.tint = ExtraTint::Warning;
            e.label = flashName_ + L" is done"; s.extras.push_back(e);
        }
        auto now = utcNowMs();
        if (auto t = state_.timers.soonest(now)) {
            NotchExtra e; e.id = OpenTimers; e.icon = static_cast<int>(ui::Icon::Hourglass); e.level = ExtraLevel::Running;
            e.label = t->paused ? t->name + L", paused" : t->name; e.value = countdownText(t->remaining(now)); e.progress = t->progress(now);
            if (t->paused) e.tint = ExtraTint::Warning;
            s.extras.push_back(e);
        }
        if (state_.awake.on()) {
            NotchExtra e; e.id = ToggleAwake + 50; e.icon = static_cast<int>(ui::Icon::Awake); e.level = ExtraLevel::Quiet; e.label = L"Staying awake";
            if (state_.awake.until()) e.value = countdownText(static_cast<std::int64_t>(state_.awake.until() - std::min(state_.awake.until(), ticks)));
            s.extras.push_back(e);
        }
    }
    bool open(int id) override {
        if (id == ToggleAwake + 50) return run(ToggleAwake);
        return id == OpenTimers ? run(id) : false;
    }
    bool translate(MSG& message) override { return window_.translate(message) || water_.translate(message) || awake_.translate(message); }
    std::vector<std::wstring> running() const override {
        std::vector<std::wstring> all; int timers = 0;
        for (const auto& t : state_.timers.all()) if (!t.paused) ++timers;
        if (timers) all.push_back(timers == 1 ? L"a timer" : number(timers) + L" timers");
        if (state_.awake.on()) all.push_back(L"Keep awake");
        return all;
    }
    void stop() override { state_.awake.stop(); try { save(); } catch (...) {} }
};
}
std::unique_ptr<Companion> makeTimersCompanion(CompanionContext& context) { return std::unique_ptr<Companion>(new TimersCompanion(context)); }
}
