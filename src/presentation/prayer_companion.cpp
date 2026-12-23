#include "companions.h"
#include "dhikr_window.h"
#include "prayer_window.h"
#include "theme.h"

namespace dayapp {
namespace {
enum Feature { OpenDhikr = 700, OpenPrayerLog, ToggleRamadan };
class PrayerCompanion : public Companion {
    DhikrWindow dhikr_;
    PrayerLogWindow log_;
public:
    explicit PrayerCompanion(CompanionContext& context) : Companion(context), dhikr_(context.directory), log_(context.directory) {}
    void start() override { dhikr_.load(); log_.load(); }
    void features(std::vector<NotchFeature>& list) const override {
        list.push_back(feature(OpenDhikr, ui::Icon::Beads, NotchCategory::Prayer, L"Tasbih",
            L"dhikr zikr tasbeeh counter beads misbaha adhkar remembrance \u0633\u0628\u062D\u0629 \u062A\u0633\u0628\u064A\u062D \u0630\u0643\u0631 \u0623\u0630\u0643\u0627\u0631 \u0645\u0633\u0628\u062D\u0629",
            dhikr_.state()).tile(3, L"Tasbih", true));
        list.push_back(feature(OpenPrayerLog, ui::Icon::PrayerLog, NotchCategory::Prayer, L"Prayer log",
            L"prayed salah salat record streak track tracker missed \u0633\u062C\u0644 \u0627\u0644\u0635\u0644\u0627\u0629 \u0635\u0644\u064A\u062A", log_.state()).tile(2, L"Prayer log", true));
        list.push_back(feature(ToggleRamadan, ui::Icon::Ramadan, NotchCategory::Prayer, L"Suhoor and iftar times",
            L"ramadan fasting fast imsak sehri suhur iftar \u0631\u0645\u0636\u0627\u0646 \u0633\u062D\u0648\u0631 \u0625\u0641\u0637\u0627\u0631 \u0635\u064A\u0627\u0645",
            context_.prayers.ramadanOn() ? L"Shown in Ramadan" : L"Off").tile(4, L"Suhoor and iftar"));
    }
    bool run(int id) override {
        switch (id) {
        case OpenDhikr: context_.show(dhikr_, OpenDhikr); return true;
        case OpenPrayerLog: context_.show(log_, OpenPrayerLog); return true;
        case ToggleRamadan: {
            bool on = !context_.prayers.ramadanOn();
            context_.prayers.turnRamadan(on);
            if (!context_.prayers.remindersConfigured()) { context_.host.extrasNotice(L"Set your city in Prayer times to see suhoor and iftar times.", false); return true; }
            context_.host.extrasChanged();
            context_.host.extrasNotice(on ? L"During Ramadan the notch shows suhoor and iftar times." : L"The notch shows the next prayer during Ramadan.", false);
            return true;
        }
        }
        return false;
    }
    bool translate(MSG& message) override { return dhikr_.translate(message) || log_.translate(message); }
};
}
std::unique_ptr<Companion> makePrayerCompanion(CompanionContext& context) { return std::unique_ptr<Companion>(new PrayerCompanion(context)); }
}
