#include "sound_window.h"
#include <commctrl.h>
#include <shellapi.h>

namespace dayapp {
using ui::Canvas; using ui::Icon; using ui::Type;
using Look = ui::Parts::Look;
SoundWindow::SoundWindow(AudioControl& audio, Options& options, std::function<void()> changed)
    : Board(L"Perch.Sound", L"Sound"), audio_(audio), options_(options), changed_(std::move(changed)) {}

void SoundWindow::make() {
    volume_ = parts.slider(Volume, L"Volume", 100); SendMessageW(volume_, TBM_SETLINESIZE, 0, 2);
    mute_ = parts.headerButton(Mute, Icon::MuteSound, L"Mute", true, true);
    for (int i = 0; i < slots; ++i) output_[i] = parts.option(Output + i, Icon::SoundOutput, L"", false, i == 0);
    microphone_ = parts.toggle(Microphone, Icon::MuteMic, L"Mute mic", false);
    settings_ = parts.card(SoundSettings, Icon::ArrowOut, L"Sound settings", L"Opens Windows Settings");
    peek_ = parts.toggle(Peek, Icon::Speaker, L"Show the volume when it changes", options_.volumePeek);
    privacy_ = parts.toggle(Privacy, Icon::Video, L"Show a dot when an app listens or watches", options_.privacyDot);
    parts.tip(peek_, L"For a moment, in the closed notch"); parts.tip(privacy_, L"In the closed notch, while an app uses the microphone or camera");
    card_ = parts.picture(L"Volume", [this](Canvas& c) {
        c.card(); c.icon(muted_ ? Icon::MuteSound : Icon::Speaker, 16, 15, 20, c.accent());
        c.text(level_ < 0 ? L"No sound output" : L"Volume", 48, 16, c.width - 80, Type::Small, c.muted());
        if (level_ >= 0) c.text(muted_ ? L"Muted" : number(level_) + L"%", 120, 12, c.width - 14, Type::Large, c.text(), Canvas::Side::Right);
    });
    none_ = parts.picture(L"No sound output", [](Canvas& c) { c.setting(Icon::SoundOutput, L"No sound output", L"Connect speakers"); });
    using_ = parts.picture(L"", [this](Canvas& c) {
        bool busy = !microphoneApp_.empty() || !cameraApp_.empty();
        c.setting(Icon::Video, !busy ? L"Mic and camera" : cameraApp_.empty() ? L"Microphone in use" : microphoneApp_.empty() ? L"Camera in use" : L"Mic and camera in use",
            !busy ? L"Not in use" : microphoneApp_.empty() ? cameraApp_ : microphoneApp_, busy);
    });
}
void SoundWindow::compose(int from) {
    if (from >= outputPages()) { put(settings_, 0, 0, 316, 44); put(peek_, 324, 0, 396, 44); put(privacy_, 324, 52, 396, 44); return; }
    put(card_, 0, 0, 316, 96); put(volume_, 16, 56, 230, 22); put(mute_, 266, 48, 36, 36);
    if (devices_.empty()) put(none_, 324, 0, 190, 44);
    for (int i = 0; i < slots && from * slots + i < static_cast<int>(devices_.size()); ++i) put(output_[i], 324, 52 * i, 190, 44);
    put(microphone_, 522, 0, 198, 44); put(using_, 522, 52, 198, 44);
}
// The two outputs in view.
void SoundWindow::paged() {
    HWND current = nullptr;
    for (int i = 0; i < slots; ++i) {
        std::size_t at = from() * slots + i; if (at >= devices_.size()) continue;
        const auto& d = devices_[at]; if (d.isDefault) current = output_[i];
        parts.title(output_[i], d.name); parts.tip(output_[i], d.name); parts.state(output_[i], d.isDefault ? L"Playing here" : L"Not in use");
        bool can = d.isDefault || audio_.canChooseOutput(); if ((IsWindowEnabled(output_[i]) != FALSE) != can) EnableWindow(output_[i], can);
    }
    if (current) parts.choose(current); else parts.chooseNone({output_[0], output_[1]});
}
void SoundWindow::opened() {
    parts.turn(peek_, options_.volumePeek); parts.turn(privacy_, options_.privacyDot);
    devices_ = audio_.outputs(); scrollTo(0); relayout();
    bool microphone = audio_.hasMicrophone(); EnableWindow(microphone_, microphone);
    parts.turn(microphone_, microphone && audio_.microphoneMuted());
    showVolume();
}
void SoundWindow::showVolume() {
    int volume = audio_.volume(); bool muted = audio_.muted();
    if (volume >= 0 && GetCapture() != volume_ && SendMessageW(volume_, TBM_GETPOS, 0, 0) != volume) SendMessageW(volume_, TBM_SETPOS, TRUE, volume);
    if (volume == level_ && muted == muted_ && (IsWindowEnabled(volume_) != FALSE) == (volume >= 0)) return;
    level_ = volume; muted_ = muted;
    EnableWindow(volume_, volume >= 0); EnableWindow(mute_, volume >= 0);
    parts.title(mute_, muted ? L"Unmute" : L"Mute"); parts.picture(mute_, muted ? Icon::Speaker : Icon::MuteSound);
    parts.title(card_, volume < 0 ? L"Windows has no sound output right now" : L"Volume, " + (muted ? L"muted" : number(volume) + L"%")); parts.redraw(card_);
}
std::wstring SoundWindow::usage() const {
    std::wstring text;
    if (!microphoneApp_.empty()) text = microphoneApp_ + L" is using the microphone.";
    if (!cameraApp_.empty()) text += (text.empty() ? L"" : L" ") + cameraApp_ + L" is using the camera.";
    return text.empty() ? L"No app is using the microphone or camera." : text;
}
void SoundWindow::update(const std::wstring& microphoneApp, const std::wstring& cameraApp) {
    if (!window_) return;
    showVolume();
    if (GetCapture() != microphone_) parts.turn(microphone_, audio_.hasMicrophone() && audio_.microphoneMuted());
    microphoneApp_ = microphoneApp; cameraApp_ = cameraApp;
    if (windowText(using_) != usage()) { parts.title(using_, usage()); parts.tip(using_, usage()); parts.redraw(using_); }
}
LRESULT SoundWindow::message(UINT message, WPARAM w, LPARAM l, bool& handled) {
    if (message != WM_HSCROLL || reinterpret_cast<HWND>(l) != volume_) return Board::message(message, w, l, handled);
    handled = true;
    int position = static_cast<int>(SendMessageW(volume_, TBM_GETPOS, 0, 0));
    try { audio_.setVolume(position); if (audio_.muted() && position > 0 && LOWORD(w) != TB_ENDTRACK) audio_.setMuted(false); }
    catch (const std::exception& error) { say(fromUtf8(error.what()), true); }
    showVolume();
    return 0;
}
void SoundWindow::command(int id, int code) {
    if (code != BN_CLICKED) return;
    if (id >= Output && id < Output + slots) {
        std::size_t at = from() * slots + id - Output;
        if (at < devices_.size() && !devices_[at].isDefault) {
            auto name = devices_[at].name;
            try { audio_.chooseOutput(devices_[at].id); } catch (...) { paged(); throw; }
            say(L"Sound now plays on " + name + L".");
            devices_ = audio_.outputs(); relayout(); showVolume(); changed_();
        }
        return;
    }
    switch (id) {
    case Mute: audio_.setMuted(!audio_.muted()); showVolume(); changed_(); return;
    case Microphone: audio_.setMicrophoneMuted(ui::Parts::on(microphone_)); changed_(); return;
    case Peek: options_.volumePeek = ui::Parts::on(peek_); changed_(); return;
    case Privacy: options_.privacyDot = ui::Parts::on(privacy_); changed_(); return;
    case SoundSettings: {
        auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(window_, L"open", L"ms-settings:sound", nullptr, nullptr, SW_SHOWNORMAL));
        if (result <= 32) say(L"Windows did not open Sound settings.", true);
        return;
    }
    }
}
}
