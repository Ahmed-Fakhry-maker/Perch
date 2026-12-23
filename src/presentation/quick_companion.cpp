#include "companions.h"
#include "quick_window.h"
#include "theme.h"
#include "../platform/worker.h"
#include <map>
#include <mutex>

namespace dayapp {
namespace {
enum Feature { OpenQuick = 1100, ToggleWiFi, ToggleBluetooth, Brighter, Dimmer, AirplaneMode, OpenWireless };
constexpr UINT quickMessage = WM_APP + 210; // the worker has an answer
constexpr std::uint64_t refreshEvery = 5000, staleAfter = 15000;
// What the worker learned, and what went wrong if anything did.
struct Answer {
    QuickState state;
    std::wstring error, done; // done: what to tell the person after a change they asked for
    bool asked = false;       // the answer to a change the person asked for, not a routine look
};
std::wstring radioName(RadioKind kind) { return kind == RadioKind::WiFi ? L"Wi-Fi" : L"Bluetooth"; }
class QuickCompanion : public Companion {
    std::unique_ptr<QuickControls> controls_;
    QuickWindow window_;
    WirelessWindow wireless_;
    QuickState state_;
    mutable std::uint64_t askedAt_ = 0;
    mutable bool asking_ = false;
    std::mutex mutex_;                         // guards the three below, shared with the worker
    std::unique_ptr<Answer> answer_;
    std::map<int, std::pair<Display, int>> wanted_; // the newest brightness asked for each screen
    bool setting_ = false;
    mutable Worker worker_;                    // last: it stops before what its jobs use
public:
    explicit QuickCompanion(CompanionContext& context)
        : Companion(context), controls_(makeQuickControls(context.options.controlSystem)),
          window_([this](const Display& d, int percent) { brightness(d, percent); }), wireless_([this](RadioKind kind, bool on) { radio(kind, on); }) {}
    ~QuickCompanion() override { stop(); }
    void start() override { ask(); }
    // Runs on the worker: reads everything, then hands the answer to the window thread.
    void read(std::wstring error, std::wstring done, bool asked) {
        std::unique_ptr<Answer> answer(new Answer);
        answer->error = std::move(error); answer->done = std::move(done); answer->asked = asked;
        try {
            answer->state.displays = controls_->displays();
            answer->state.radios = controls_->radios();
            answer->state.network = controls_->wifiNetwork(answer->state.signal);
        } catch (const std::exception& e) { if (answer->error.empty()) answer->error = fromUtf8(e.what()); }
        answer->state.loaded = true;
        HWND target;
        { std::lock_guard<std::mutex> lock(mutex_); answer_ = std::move(answer); target = context_.messages; }
        if (target) PostMessageW(target, quickMessage, 0, 0);
    }
    void ask() const {
        auto now = GetTickCount64();
        if (asking_ && now - askedAt_ < 30000) return; // one look at a time, unless an answer was lost
        asking_ = true; askedAt_ = now;
        auto self = const_cast<QuickCompanion*>(this);
        worker_.post([self] { self->read(L"", L"", false); });
    }
    void brightness(const Display& display, int percent) {
        int key = display.builtIn ? -1 : static_cast<int>(display.order);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            wanted_[key] = {display, percent};
            if (setting_) return; // the job already running takes the newest value
            setting_ = true;
        }
        worker_.post([this] {
            for (;;) {
                std::pair<Display, int> next;
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    if (wanted_.empty()) { setting_ = false; return; }
                    next = wanted_.begin()->second; wanted_.erase(wanted_.begin());
                }
                try { controls_->setBrightness(next.first, next.second); }
                catch (const std::exception& e) { read(fromUtf8(e.what()), L"", true); }
            }
        });
        for (auto& d : state_.displays) if (d.builtIn == display.builtIn && d.order == display.order) d.brightness = percent;
    }
    void radio(RadioKind kind, bool on) {
        asking_ = true; askedAt_ = GetTickCount64();
        worker_.post([this, kind, on] {
            std::wstring error;
            try { controls_->setRadio(kind, on); } catch (const std::exception& e) { error = fromUtf8(e.what()); }
            read(error, error.empty() ? radioName(kind) + (on ? L" is on." : L" is off.") : L"", true);
        });
    }
    std::wstring wifiState() const {
        const Radio* r = state_.radio(RadioKind::WiFi);
        if (!state_.loaded) return L"";
        if (!r) return L"Not on this computer";
        if (!r->on) return L"Off";
        return state_.network.empty() ? L"On" : state_.network;
    }
    std::wstring bluetoothState() const {
        const Radio* r = state_.radio(RadioKind::Bluetooth);
        return !state_.loaded ? L"" : !r ? L"Not on this computer" : onOff(r->on);
    }
    std::wstring brightnessState() const {
        return state_.displays.empty() ? L"" : number(state_.displays.front().brightness) + L"%";
    }
    void features(std::vector<NotchFeature>& list) const override {
        if (GetTickCount64() - askedAt_ > staleAfter) ask(); // fresh states for the next look
        list.push_back(feature(OpenQuick, ui::Icon::Brightness, NotchCategory::Pc, L"Brightness",
            L"screen display monitor dim dimmer bright brighter darker light ddc "
            L"\u0627\u0644\u0633\u0637\u0648\u0639 \u0627\u0644\u0634\u0627\u0634\u0629 \u0627\u0644\u0625\u0636\u0627\u0621\u0629",
            brightnessState()).tile(3, L"Brightness", true));
        list.push_back(feature(OpenWireless, ui::Icon::Wifi, NotchCategory::Pc, L"Wireless",
            L"wifi bluetooth network radio airplane \u0644\u0627\u0633\u0644\u0643\u064A", wifiState()).tile(4, L"Wireless", true));
        list.push_back(feature(ToggleWiFi, ui::Icon::Wifi, NotchCategory::Pc, L"Wi-Fi",
            L"wifi wireless wlan network internet connect disconnect radio \u0648\u0627\u064A \u0641\u0627\u064A \u0627\u0644\u0634\u0628\u0643\u0629 \u0627\u0644\u0625\u0646\u062A\u0631\u0646\u062A", wifiState()));
        list.push_back(feature(ToggleBluetooth, ui::Icon::Bluetooth, NotchCategory::Pc, L"Bluetooth",
            L"bt headphones earbuds headset mouse keyboard pair devices radio \u0628\u0644\u0648\u062A\u0648\u062B", bluetoothState()));
        list.push_back(feature(Brighter, ui::Icon::Brighter, NotchCategory::Pc, L"Brighter screen",
            L"brightness up increase more light", brightnessState()));
        list.push_back(feature(Dimmer, ui::Icon::Dimmer, NotchCategory::Pc, L"Dimmer screen",
            L"brightness down decrease less darker dim", brightnessState()));
        list.push_back(feature(AirplaneMode, ui::Icon::Airplane, NotchCategory::Pc, L"Airplane mode",
            L"flight plane offline radios settings \u0648\u0636\u0639 \u0627\u0644\u0637\u064A\u0631\u0627\u0646"));
    }
    bool run(int id) override {
        switch (id) {
        case OpenQuick: show(); return true;
        case OpenWireless: showWireless(); return true;
        case ToggleWiFi:
        case ToggleBluetooth: {
            RadioKind kind = id == ToggleWiFi ? RadioKind::WiFi : RadioKind::Bluetooth;
            const Radio* r = state_.radio(kind);
            if (!r || !r->usable) { showWireless(); wireless_.focusRadio(kind); return true; } // the tool explains why
            radio(kind, !r->on);
            context_.host.extrasNotice(L"Turning " + radioName(kind) + (r->on ? L" off\u2026" : L" on\u2026"), false);
            return true;
        }
        case Brighter:
        case Dimmer: {
            if (state_.displays.empty()) { show(); return true; }
            int step = id == Brighter ? 10 : -10, first = -1;
            auto displays = state_.displays;
            for (const auto& d : displays) {
                int level = std::max(0, std::min(100, (d.brightness + (step > 0 ? 0 : 9)) / 10 * 10 + step));
                if (first < 0) first = level;
                brightness(d, level);
            }
            context_.host.extrasNotice(L"Brightness " + number(first) + L"%", false);
            context_.host.extrasChanged();
            return true;
        }
        case AirplaneMode: {
            auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", L"ms-settings:network-airplanemode", nullptr, nullptr, SW_SHOWNORMAL));
            if (result <= 32) context_.host.extrasNotice(L"Windows did not open Settings.", true);
            return true;
        }
        }
        return false;
    }
    bool open(int id) override {
        if (id == ToggleWiFi || id == ToggleBluetooth) { showWireless(); wireless_.focusRadio(id == ToggleWiFi ? RadioKind::WiFi : RadioKind::Bluetooth); return true; }
        return id == OpenQuick || id == OpenWireless ? run(id) : false;
    }
    void show() { ask(); context_.show(window_, OpenQuick); }
    void showWireless() { ask(); context_.show(wireless_, OpenWireless); }
    void tick() override {
        if ((window_.visible() || wireless_.visible()) && GetTickCount64() - askedAt_ >= refreshEvery) ask();
    }
    bool message(UINT message, WPARAM, LPARAM, LRESULT& result) override {
        if (message != quickMessage) return false;
        result = 0;
        std::unique_ptr<Answer> answer;
        { std::lock_guard<std::mutex> lock(mutex_); answer = std::move(answer_); }
        if (!answer) return true;
        asking_ = false;
        auto before = brightnessState() + L"|" + wifiState() + L"|" + bluetoothState();
        state_ = std::move(answer->state);
        window_.update(state_); wireless_.update(state_);
        if (window_.visible() || wireless_.visible()) {
            auto report = [&](const std::wstring& text, bool error) { if (wireless_.visible()) wireless_.report(text, error); else window_.report(text, error); };
            if (!answer->error.empty()) report(answer->error, true);
            else if (answer->asked) report(answer->done, false);
        } else if (answer->asked) {
            // Changes asked for from the feature list are answered in the notch.
            if (!answer->error.empty()) context_.host.extrasNotice(answer->error, true);
            else if (!answer->done.empty()) context_.host.extrasNotice(answer->done, false);
        }
        if (before != brightnessState() + L"|" + wifiState() + L"|" + bluetoothState()) context_.host.extrasChanged();
        return true;
    }
    bool translate(MSG& message) override { return window_.translate(message) || wireless_.translate(message); }
    void stop() override {
        // What the controls made on the worker's thread is released there, before it leaves COM.
        worker_.shutdown([this] { controls_.reset(); });
    }
};
}
std::unique_ptr<Companion> makeQuickCompanion(CompanionContext& context) { return std::unique_ptr<Companion>(new QuickCompanion(context)); }
}
