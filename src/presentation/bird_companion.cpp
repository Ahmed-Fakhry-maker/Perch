#include "companions.h"
#include "bird.h"
#include "bird_window.h"

namespace dayapp {
namespace {
enum Feature { OpenBird = 1700, ToggleBird };
constexpr DWORD awayMs = 20 * 60000;
class BirdCompanion : public Companion {
    BirdWindow::Options options_;
    BirdWindow window_;
public:
    explicit BirdCompanion(CompanionContext& context) : Companion(context), window_(options_, [this](int) { save(); }) {}
    void start() override {
        options_.on = context_.store.flag(L"Bird", false);
        options_.sleeps = context_.store.flag(L"BirdSleeps", true);
        options_.onDock = context_.store.flag(L"BirdOnDock", false);
    }
    void save() {
        context_.store.set(L"Bird", options_.on ? 1 : 0);
        context_.store.set(L"BirdSleeps", options_.sleeps ? 1 : 0);
        context_.store.set(L"BirdOnDock", options_.onDock ? 1 : 0);
        context_.host.extrasChanged();
    }
    static bool night() { SYSTEMTIME t{}; GetLocalTime(&t); return t.wHour >= 23 || t.wHour < 6; }
    static bool away() {
        LASTINPUTINFO last{sizeof(last)};
        return GetLastInputInfo(&last) && GetTickCount() - last.dwTime >= awayMs;
    }
    // Runs after the other companions, so it sees everything the notch is about to show.
    void snapshot(NotchSnapshot& s) override {
        if (!options_.on) return;
        BirdMood mood = BirdMood::Perched;
        if (s.doneFeedback) mood = BirdMood::Cheering;
        else if (s.duePreview || (s.power && s.powerSeconds <= 60) || firstExtra(s, ExtraLevel::Urgent)) mood = BirdMood::Alert;
        else if (s.media && s.mediaPlaying) mood = BirdMood::Listening;
        else if (options_.sleeps && (night() || away())) mood = BirdMood::Asleep;
        // On the dock while it shows; otherwise back on the notch, so turning the dock off never loses the bird.
        if (options_.onDock && context_.store.flag(L"Dock", false)) s.dockBird = static_cast<int>(mood);
        else s.bird = static_cast<int>(mood);
    }
    void features(std::vector<NotchFeature>& list) const override {
        list.push_back(feature(OpenBird, ui::Icon::Bird, NotchCategory::Settings, L"Perch bird", L"mascot companion pet logo character sparrow \u0639\u0635\u0641\u0648\u0631 \u0637\u0627\u0626\u0631", onOff(options_.on)));
        list.push_back(feature(ToggleBird, ui::Icon::NotchBird, NotchCategory::Settings, L"Bird on the notch", L"mascot companion pet show hide \u0639\u0635\u0641\u0648\u0631", onOff(options_.on)));
    }
    bool run(int id) override {
        if (id == OpenBird) { context_.show(window_, OpenBird); return true; }
        if (id == birdToDock || id == birdToNotch) { // dragged from one to the other
            bool toDock = id == birdToDock;
            if (toDock && !context_.store.flag(L"Dock", false)) { context_.host.extrasNotice(L"Turn on the dock first, then the bird can sit on it.", false); return true; }
            if (options_.onDock == toDock) return true;
            options_.onDock = toDock;
            save();
            window_.update(); // no message: the bird is seen landing
            return true;
        }
        if (id != ToggleBird) return false;
        options_.on = !options_.on;
        save();
        window_.update();
        context_.host.extrasNotice(options_.on ? L"Perch's bird sits on the closed notch." : L"The bird has flown off the notch.", false);
        return true;
    }
    bool translate(MSG& message) override { return window_.translate(message); }
};
}
std::unique_ptr<Companion> makeBirdCompanion(CompanionContext& context) { return std::unique_ptr<Companion>(new BirdCompanion(context)); }
}
