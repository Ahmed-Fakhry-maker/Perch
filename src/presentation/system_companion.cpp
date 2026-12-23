#include "companions.h"
#include "card_stack.h"
#include "system_window.h"
#include "../platform/system_reader.h"
#include "theme.h"

namespace dayapp {
namespace {
enum Feature { OpenSystem = 900, ShowBattery, ToggleUseInNotch, ToggleWarnings };
static_assert(ToggleWarnings == static_cast<int>(ExtraSetting::BatteryWarnings), "the settings screens use these numbers");
constexpr std::uint64_t peekLength = 4000, batteryEvery = 5000;
std::wstring percent(double value) { return number(static_cast<int>(value + .5)) + L"%"; }
class SystemCompanion : public Companion {
    SystemWindow::Options options_;
    SystemWindow window_;
    SystemReader reader_;
    Readings last_;
    BatteryWatch watch_;
    std::uint64_t peekUntil_ = 0, readAt_ = 0, batteryAt_ = 0;
    std::wstring peekLabel_, peekValue_;
    bool batteryChanged_ = false;
    // Cards and notch notices about the real battery. Tests open the tool, which only reads,
    // but must not get cards from the battery of the computer they run on.
    bool live_;
public:
    explicit SystemCompanion(CompanionContext& context)
        : Companion(context), window_(options_, [this] { save(); context_.host.extrasChanged(); }), live_(context.options.controlSystem) {}
    void start() override {
        options_.batteryWarnings = context_.store.flag(L"BatteryWarnings", true);
        options_.chargerPeeks = context_.store.flag(L"ChargerPeeks", true);
        options_.inNotch = context_.store.flag(L"SystemInNotch", false);
        last_.battery = SystemReader::battery(); batteryAt_ = GetTickCount64();
        notice(last_.battery);
    }
    void notice(const Battery& battery) { if (live_) react(watch_.update(battery)); }
    void save() {
        context_.store.set(L"BatteryWarnings", options_.batteryWarnings ? 1 : 0);
        context_.store.set(L"ChargerPeeks", options_.chargerPeeks ? 1 : 0);
        context_.store.set(L"SystemInNotch", options_.inNotch ? 1 : 0);
    }
    // The processor needs two readings, so until the tool or the notch takes them this says how full the memory is.
    std::wstring use() const {
        if (last_.cpu >= 0 && GetTickCount64() - readAt_ < 5000) return L"CPU " + percent(last_.cpu);
        MEMORYSTATUSEX memory{}; memory.dwLength = sizeof(memory);
        return GlobalMemoryStatusEx(&memory) ? L"Memory " + percent(memory.dwMemoryLoad) : L"";
    }
    std::wstring batteryState() const {
        const auto& b = last_.battery;
        if (!b.present) return L"No battery";
        return (b.percent < 0 ? std::wstring(L"Unknown") : number(b.percent) + L"%") + (b.charging ? L", charging" : b.plugged ? L", plugged in" : L"");
    }
    void features(std::vector<NotchFeature>& list) const override {
        list.push_back(feature(OpenSystem, ui::Icon::Gauge, NotchCategory::Pc, L"System",
            L"cpu processor memory ram disk drive drives storage free space network speed download upload usage performance task manager "
            L"\u0627\u0644\u0646\u0638\u0627\u0645 \u0627\u0644\u0645\u0639\u0627\u0644\u062C \u0627\u0644\u0630\u0627\u0643\u0631\u0629 \u0627\u0644\u0642\u0631\u0635 \u0627\u0644\u0634\u0628\u0643\u0629",
            use()).tile(5, L"System", true));
        list.push_back(feature(ShowBattery, ui::Icon::Battery, NotchCategory::Pc, L"Battery",
            L"power charge charging charger percent plugged unplugged laptop saver low \u0627\u0644\u0628\u0637\u0627\u0631\u064A\u0629 \u0634\u062D\u0646 \u0627\u0644\u0634\u0627\u062D\u0646", batteryState()));
        list.push_back(feature(ToggleUseInNotch, ui::Icon::NotchSystem, NotchCategory::Settings, L"System use in the notch",
            L"cpu processor memory ram show closed usage", onOff(options_.inNotch)));
        list.push_back(feature(ToggleWarnings, ui::Icon::Battery, NotchCategory::Settings, L"Low battery warnings",
            L"power charge charger cards \u0627\u0644\u0628\u0637\u0627\u0631\u064A\u0629", last_.battery.present ? onOff(options_.batteryWarnings) : L"No battery"));
    }
    void read(std::uint64_t now) {
        last_ = reader_.read(now); readAt_ = now; batteryAt_ = now;
        notice(last_.battery);
    }
    bool run(int id) override {
        switch (id) {
        case OpenSystem:
        case ShowBattery:
            read(GetTickCount64()); window_.update(last_);
            context_.show(window_, OpenSystem);
            return true;
        case ToggleWarnings:
            if (!last_.battery.present) { context_.host.extrasNotice(L"This computer has no battery.", false); return true; }
            options_.batteryWarnings = !options_.batteryWarnings; save();
            context_.host.extrasNotice(options_.batteryWarnings ? L"A card warns you at 20% and at 10%." : L"No more warnings about the battery.", false);
            return true;
        case ToggleUseInNotch:
            options_.inNotch = !options_.inNotch; save();
            if (options_.inNotch) read(GetTickCount64());
            context_.host.extrasChanged();
            context_.host.extrasNotice(options_.inNotch ? L"The closed notch shows processor and memory use when nothing else is going on." : L"The notch no longer shows system use.", false);
            return true;
        }
        return false;
    }
    bool open(int id) override { return id == OpenSystem || id == ShowBattery ? run(id) : false; }
    void react(BatteryWatch::Event event) {
        const auto& b = last_.battery;
        auto left = b.secondsLeft >= 0 ? L", " + timeLeftText(b.secondsLeft) : std::wstring();
        switch (event) {
        case BatteryWatch::Event::Plugged:
        case BatteryWatch::Event::Unplugged:
            if (!options_.chargerPeeks) return;
            peekLabel_ = event == BatteryWatch::Event::Plugged ? L"Charging" : L"On battery";
            peekValue_ = number(b.percent) + L"%" + (event == BatteryWatch::Event::Unplugged ? left : L"");
            peekUntil_ = GetTickCount64() + peekLength;
            context_.host.extrasChanged();
            return;
        case BatteryWatch::Event::Low:
        case BatteryWatch::Event::Critical: {
            if (!options_.batteryWarnings) return;
            bool critical = event == BatteryWatch::Event::Critical;
            Card card; card.key = L"battery"; card.heading = L"Battery"; card.urgent = critical;
            card.title = critical ? L"Battery very low" : L"Battery low";
            card.body = number(b.percent) + L"% left" + left + (critical ? L". Connect the charger now, or save your work." : L". Connect the charger soon.");
            card.actions = {L"OK"};
            context_.host.extrasCards().close(L"battery");
            context_.host.extrasCards().show(std::move(card));
            context_.host.extrasChanged();
            return;
        }
        case BatteryWatch::Event::None: return;
        }
    }
    void tick() override {
        auto now = GetTickCount64();
        bool visible = window_.visible();
        if (visible || options_.inNotch) {
            if (now - readAt_ >= (visible ? 1000u : 2000u) - 100) {
                read(now);
                if (visible) window_.update(last_);
                if (options_.inNotch) context_.host.extrasChanged();
            }
        } else if (batteryChanged_ || now - batteryAt_ >= batteryEvery) {
            auto before = last_.battery.percent; bool plugged = last_.battery.plugged;
            last_.battery = SystemReader::battery(); batteryAt_ = now;
            notice(last_.battery);
            if (before != last_.battery.percent || plugged != last_.battery.plugged) context_.host.extrasChanged();
        }
        batteryChanged_ = false;
        if (peekUntil_ && now >= peekUntil_) { peekUntil_ = 0; context_.host.extrasChanged(); }
    }
    void snapshot(NotchSnapshot& s) override {
        const auto& b = last_.battery;
        if (peekUntil_ && GetTickCount64() < peekUntil_) {
            NotchExtra e; e.id = ShowBattery; e.icon = static_cast<int>(ui::Icon::Battery); e.level = ExtraLevel::Urgent;
            e.label = peekLabel_; e.value = peekValue_; s.extras.push_back(e);
        }
        if (live_ && options_.batteryWarnings && b.present && !b.plugged && b.percent >= 0 && b.percent <= watch_.low) {
            NotchExtra e; e.id = ShowBattery; e.icon = static_cast<int>(ui::Icon::Battery); e.level = ExtraLevel::Running;
            e.tint = b.percent <= watch_.critical ? ExtraTint::Danger : ExtraTint::Warning;
            e.label = L"Battery"; e.value = number(b.percent) + L"%"; e.progress = b.percent / 100.0;
            s.extras.push_back(e);
        }
        if (options_.inNotch && last_.cpu >= 0) {
            NotchExtra e; e.id = OpenSystem; e.icon = static_cast<int>(ui::Icon::Gauge); e.level = ExtraLevel::Quiet;
            e.label = L"CPU " + percent(last_.cpu);
            if (last_.memoryTotal) e.value = L"RAM " + percent(100.0 * last_.memoryUsed / last_.memoryTotal);
            s.extras.push_back(e);
        }
    }
    bool message(UINT message, WPARAM w, LPARAM, LRESULT&) override {
        if (message == WM_POWERBROADCAST && w == PBT_APMPOWERSTATUSCHANGE) batteryChanged_ = true;
        return false;
    }
    bool translate(MSG& message) override { return window_.translate(message); }
};
}
std::unique_ptr<Companion> makeSystemCompanion(CompanionContext& context) { return std::unique_ptr<Companion>(new SystemCompanion(context)); }
}
