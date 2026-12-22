#include "sound_window.h"
#include <commctrl.h>

namespace dayapp {
SoundWindow::SoundWindow(AudioControl& audio, Options& options, std::function<void()> changed)
    : Panel(L"Perch.Sound", L"Sound"), audio_(audio), options_(options), changed_(std::move(changed)) {}

void SoundWindow::build() {
    INITCOMMONCONTROLSEX classes{sizeof(classes), ICC_BAR_CLASSES}; InitCommonControlsEx(&classes); // the volume slider
    title_ = label(L"Sound", Font::Title);
    outputLabel_ = label(L"Output", Font::Small);
    output_ = choice(Output, {}, -1);
    settings_ = button(L"Sound settings", SoundSettings);
    volumeLabel_ = label(L"Volume", Font::Small);
    volume_ = control(TRACKBAR_CLASSW, L"Volume", Volume, WS_TABSTOP | TBS_HORZ | TBS_NOTICKS | TBS_DOWNISLEFT);
    SendMessageW(volume_, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100));
    SendMessageW(volume_, TBM_SETPAGESIZE, 0, 10); SendMessageW(volume_, TBM_SETLINESIZE, 0, 2);
    level_ = label(L"", Font::Strong, SS_RIGHT);
    mute_ = button(L"Mute", Mute);
    microphoneTitle_ = label(L"Microphone and camera", Font::Strong);
    microphone_ = check(L"Mute the microphone", Microphone, false);
    using_ = label(L"", Font::Small);
    optionsTitle_ = label(L"In the notch", Font::Strong);
    peek_ = check(L"Show the volume for a moment when it changes", Peek, options_.volumePeek);
    privacy_ = check(L"Show a dot while an app uses the microphone or camera", Privacy, options_.privacyDot);
    status_ = label(L"", Font::Small);
    useStatus(status_);
}
int SoundWindow::arrange(int width) {
    int y = 8;
    place(title_, 0, y, width, 32); y += 42;
    place(outputLabel_, 0, y, width, 20); y += 22;
    place(output_, 0, y, width - 170, 32); place(settings_, width - 160, y - 2, 160, 36); y += 46;
    place(volumeLabel_, 0, y, width, 20); y += 22;
    place(volume_, 0, y, width - 190, 36); place(level_, width - 180, y, 64, 36); place(mute_, width - 106, y, 106, 36); y += 50;
    place(microphoneTitle_, 0, y, width, 24); y += 30;
    place(microphone_, 0, y, width, 32); y += 36;
    place(using_, 0, y, width, 40); y += 48;
    place(optionsTitle_, 0, y, width, 24); y += 30;
    place(peek_, 0, y, width, 32); y += 36;
    place(privacy_, 0, y, width, 40); y += 48;
    place(status_, 0, y, width, 40);
    return y + 44;
}
void SoundWindow::opened() {
    setChecked(peek_, options_.volumePeek); setChecked(privacy_, options_.privacyDot);
    showDevices(); showVolume();
    bool microphone = audio_.hasMicrophone();
    EnableWindow(microphone_, microphone);
    setChecked(microphone_, microphone && audio_.microphoneMuted());
    say(audio_.available() ? L"" : L"Windows has no sound output right now.", !audio_.available());
}
void SoundWindow::showDevices() {
    devices_ = audio_.outputs();
    SendMessageW(output_, CB_RESETCONTENT, 0, 0);
    int current = -1;
    for (std::size_t i = 0; i < devices_.size(); ++i) {
        SendMessageW(output_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(devices_[i].name.c_str()));
        if (devices_[i].isDefault) current = static_cast<int>(i);
    }
    SendMessageW(output_, CB_SETCURSEL, current, 0);
    EnableWindow(output_, devices_.size() > 1 && audio_.canChooseOutput());
}
void SoundWindow::showVolume() {
    int volume = audio_.volume(); bool muted = audio_.muted();
    EnableWindow(volume_, volume >= 0); EnableWindow(mute_, volume >= 0);
    if (volume >= 0 && GetFocus() != volume_) SendMessageW(volume_, TBM_SETPOS, TRUE, volume);
    setText(level_, volume < 0 ? L"" : muted ? L"Muted" : number(volume) + L"%");
    setText(mute_, muted ? L"Unmute" : L"Mute");
}
void SoundWindow::update(const std::wstring& microphoneApp, const std::wstring& cameraApp) {
    if (!window_) return;
    showVolume();
    if (GetFocus() != microphone_) setChecked(microphone_, audio_.hasMicrophone() && audio_.microphoneMuted());
    std::wstring text;
    if (!microphoneApp.empty()) text = microphoneApp + L" is using the microphone.";
    if (!cameraApp.empty()) text += (text.empty() ? L"" : L" ") + cameraApp + L" is using the camera.";
    setText(using_, text.empty() ? L"No app is using the microphone or camera." : text);
}
LRESULT SoundWindow::message(UINT message, WPARAM w, LPARAM l, bool& handled) {
    if (message == WM_HSCROLL && reinterpret_cast<HWND>(l) == volume_) {
        handled = true;
        int position = static_cast<int>(SendMessageW(volume_, TBM_GETPOS, 0, 0));
        try { audio_.setVolume(position); if (audio_.muted() && position > 0 && LOWORD(w) != TB_ENDTRACK) audio_.setMuted(false); }
        catch (const std::exception& error) { say(fromUtf8(error.what()), true); }
        showVolume();
        return 0;
    }
    handled = false;
    return 0;
}
void SoundWindow::command(int id, int code) {
    if (id == Output && code == CBN_SELCHANGE) {
        int i = selected(output_);
        if (i >= 0 && i < static_cast<int>(devices_.size()) && !devices_[i].isDefault) {
            audio_.chooseOutput(devices_[i].id);
            say(L"Sound now plays on " + devices_[i].name + L".");
            showDevices(); showVolume(); changed_();
        }
        return;
    }
    if (code != BN_CLICKED) return;
    switch (id) {
    case Mute: audio_.setMuted(!audio_.muted()); showVolume(); changed_(); return;
    case Microphone: audio_.setMicrophoneMuted(checked(microphone_)); changed_(); return;
    case Peek: options_.volumePeek = checked(peek_); changed_(); return;
    case Privacy: options_.privacyDot = checked(privacy_); changed_(); return;
    case SoundSettings: {
        auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(window_, L"open", L"ms-settings:sound", nullptr, nullptr, SW_SHOWNORMAL));
        if (result <= 32) say(L"Windows did not open Sound settings.", true);
        return;
    }
    }
}
}
