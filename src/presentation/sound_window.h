#pragma once
#include "panel.h"
#include "../platform/audio_control.h"
#include <functional>

namespace dayapp {
// The sound output, its volume, the microphone, and who is using the microphone or camera.
class SoundWindow : public ui::Panel {
public:
    struct Options { bool volumePeek = true, privacyDot = true; };
    SoundWindow(AudioControl& audio, Options& options, std::function<void()> changed);
    void update(const std::wstring& microphoneApp, const std::wstring& cameraApp); // Windows' state, while open
    void focusOutput() { if (window_) SetFocus(output_); }
    void focusMicrophone() { if (window_) SetFocus(microphone_); }
private:
    enum { Output = 1201, SoundSettings, Volume, Mute, Microphone, Peek, Privacy };
    AudioControl& audio_;
    Options& options_;
    std::function<void()> changed_;
    std::vector<AudioDevice> devices_;
    HWND title_ = nullptr, outputLabel_ = nullptr, output_ = nullptr, settings_ = nullptr, volumeLabel_ = nullptr, volume_ = nullptr, level_ = nullptr, mute_ = nullptr;
    HWND microphoneTitle_ = nullptr, microphone_ = nullptr, using_ = nullptr, optionsTitle_ = nullptr, peek_ = nullptr, privacy_ = nullptr, status_ = nullptr;

    void build() override;
    int arrange(int width) override;
    HWND first() override { return volume_; }
    void opened() override;
    void command(int id, int code) override;
    LRESULT message(UINT message, WPARAM w, LPARAM l, bool& handled) override;
    void showDevices();
    void showVolume();
};
}
