#include "companions.h"
#include "sound_window.h"
#include "theme.h"

namespace dayapp {
namespace {
enum Feature { OpenSound = 1000, ToggleMute, ToggleMicrophone, ChooseOutput, TogglePrivacy };
static_assert(TogglePrivacy == static_cast<int>(ExtraSetting::PrivacyDot), "the settings screens use these numbers");
constexpr UINT audioMessage = WM_APP + 200;
constexpr std::uint64_t peekLength = 1500, privacyEvery = 2000;
class SoundCompanion : public Companion {
    std::unique_ptr<AudioControl> audio_;
    SoundWindow::Options options_;
    SoundWindow window_;
    bool live_;
    std::wstring microphoneApp_, cameraApp_;
    std::uint64_t peekUntil_ = 0, privacyAt_ = 0;
    int peekVolume_ = 0; bool peekMuted_ = false;
public:
    explicit SoundCompanion(CompanionContext& context)
        : Companion(context), audio_(makeAudioControl(context.options.controlSystem)),
          window_(*audio_, options_, [this] { save(); context_.host.extrasChanged(); }), live_(context.options.controlSystem) {}
    void start() override {
        options_.volumePeek = context_.store.flag(L"VolumePeek", true);
        options_.privacyDot = context_.store.flag(L"PrivacyDot", true);
        if (live_ && context_.messages) audio_->watch(context_.messages, audioMessage);
    }
    void save() {
        context_.store.set(L"VolumePeek", options_.volumePeek ? 1 : 0);
        context_.store.set(L"PrivacyDot", options_.privacyDot ? 1 : 0);
    }
    void features(std::vector<NotchFeature>& list) const override {
        auto& audio = *audio_;
        int volume = audio.volume(); bool muted = audio.muted();
        std::wstring output;
        for (const auto& d : audio.outputs()) if (d.isDefault) output = d.name;
        list.push_back(feature(OpenSound, ui::Icon::Speaker, NotchCategory::Pc, L"Sound",
            L"volume speaker speakers headphones audio output louder quieter loud quiet \u0627\u0644\u0635\u0648\u062A \u0645\u0633\u062A\u0648\u0649 \u0633\u0645\u0627\u0639\u0629",
            volume < 0 ? L"" : muted ? L"Muted" : number(volume) + L"%").tile(1, L"Sound", true));
        list.push_back(feature(ToggleMute, ui::Icon::MuteSound, NotchCategory::Pc, L"Mute sound",
            L"silence silent unmute speakers volume off \u0643\u062A\u0645 \u0627\u0644\u0635\u0648\u062A", onOff(muted)));
        list.push_back(feature(ToggleMicrophone, ui::Icon::MuteMic, NotchCategory::Pc, L"Mute microphone",
            L"mic unmute meeting call privacy \u0643\u062A\u0645 \u0627\u0644\u0645\u064A\u0643\u0631\u0648\u0641\u0648\u0646",
            audio.hasMicrophone() ? onOff(audio.microphoneMuted()) : L"No microphone"));
        list.push_back(feature(TogglePrivacy, ui::Icon::Video, NotchCategory::Settings, L"Microphone and camera dot",
            L"mic privacy notch listening watching", onOff(options_.privacyDot)));
        list.push_back(feature(ChooseOutput, ui::Icon::SoundOutput, NotchCategory::Pc, L"Sound output",
            L"device speakers headphones headset bluetooth switch default playback \u0645\u062E\u0631\u062C \u0627\u0644\u0635\u0648\u062A", output));
    }
    bool run(int id) override {
        auto& audio = *audio_;
        switch (id) {
        case OpenSound: show(); return true;
        case ChooseOutput: show(); window_.focusOutput(); return true;
        case ToggleMute: {
            bool on = !audio.muted(); audio.setMuted(on);
            context_.host.extrasNotice(on ? L"Sound is muted." : L"Sound is on.", false);
            context_.host.extrasChanged(); return true;
        }
        case ToggleMicrophone: {
            if (!audio.hasMicrophone()) { context_.host.extrasNotice(L"Windows has no microphone to mute.", true); return true; }
            bool on = !audio.microphoneMuted(); audio.setMicrophoneMuted(on);
            context_.host.extrasNotice(on ? L"The microphone is muted for every app." : L"The microphone is on.", false);
            context_.host.extrasChanged(); return true;
        }
        }
        return false;
    }
    bool open(int id) override {
        if (id == ToggleMicrophone) { show(); window_.focusMicrophone(); return true; }
        return id == OpenSound ? run(id) : false;
    }
    // The tool says at once who is using the microphone or camera, as last read.
    void show() { context_.show(window_, OpenSound); window_.update(microphoneApp_, cameraApp_); }
    void tick() override {
        auto now = GetTickCount64();
        bool visible = window_.visible();
        if ((options_.privacyDot || visible) && now - privacyAt_ >= privacyEvery && audio_->usageMayHaveChanged()) {
            privacyAt_ = now;
            auto microphone = audio_->usedBy(false), camera = audio_->usedBy(true);
            if (microphone != microphoneApp_ || camera != cameraApp_) { microphoneApp_ = microphone; cameraApp_ = camera; context_.host.extrasChanged(); }
        }
        if (visible) window_.update(microphoneApp_, cameraApp_);
        if (peekUntil_ && now >= peekUntil_) { peekUntil_ = 0; context_.host.extrasChanged(); }
    }
    void snapshot(NotchSnapshot& s) override {
        if (peekUntil_ && GetTickCount64() < peekUntil_) {
            NotchExtra e; e.id = OpenSound; e.icon = static_cast<int>(ui::Icon::Speaker); e.level = ExtraLevel::Urgent;
            e.label = L"Volume"; e.value = peekMuted_ ? L"Muted" : number(peekVolume_) + L"%"; e.progress = peekMuted_ ? 0 : peekVolume_ / 100.0;
            s.extras.push_back(e);
        }
        if (options_.privacyDot) s.privacy = (microphoneApp_.empty() ? 0 : NotchSnapshot::Microphone) | (cameraApp_.empty() ? 0 : NotchSnapshot::Camera);
    }
    bool message(UINT message, WPARAM w, LPARAM l, LRESULT& result) override {
        if (message != audioMessage) return false;
        result = 0;
        if (static_cast<int>(w) == -1) { audio_->watch(context_.messages, audioMessage); context_.host.extrasChanged(); return true; }
        if (window_.visible()) return true; // the tool shows it already
        if (options_.volumePeek) { peekVolume_ = static_cast<int>(w); peekMuted_ = l != 0; peekUntil_ = GetTickCount64() + peekLength; context_.host.extrasChanged(); }
        return true;
    }
    bool translate(MSG& message) override { return window_.translate(message); }
    void stop() override { audio_->stopWatching(); }
};
}
std::unique_ptr<Companion> makeSoundCompanion(CompanionContext& context) { return std::unique_ptr<Companion>(new SoundCompanion(context)); }
}
