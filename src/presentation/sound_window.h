#pragma once
#include "board.h"
#include "../platform/audio_control.h"
#include <functional>

namespace dayapp {
// The sound output, its volume, the microphone, and who is using the microphone or camera.
class SoundWindow : public ui::Board {
public:
    struct Options { bool volumePeek = true, privacyDot = true; };
    SoundWindow(AudioControl& audio, Options& options, std::function<void()> changed);
    void update(const std::wstring& microphoneApp, const std::wstring& cameraApp); // Windows' state, while open
    void focusOutput() { if (window_) { scrollTo(0); SetFocus(output_[0]); } }
    void focusMicrophone() { if (window_) { scrollTo(0); SetFocus(microphone_); } }
private:
    enum { SoundSettings = 1202, Volume, Mute, Microphone, Peek, Privacy, Output = 1210 };
    static constexpr int slots = 2;
    AudioControl& audio_;
    Options& options_;
    std::function<void()> changed_;
    std::vector<AudioDevice> devices_;
    int level_ = -1; bool muted_ = false;
    std::wstring microphoneApp_, cameraApp_;
    HWND card_ = nullptr, volume_ = nullptr, mute_ = nullptr, output_[slots]{}, microphone_ = nullptr, using_ = nullptr;
    HWND none_ = nullptr, settings_ = nullptr, peek_ = nullptr, privacy_ = nullptr;

    void make() override;
    Rows rows() const override { return {outputPages() + 1, 1}; }
    void compose(int from) override;
    void paged() override;
    HWND first() override { return IsWindowEnabled(volume_) ? volume_ : IsWindowEnabled(microphone_) ? microphone_ : settings_; }
    void opened() override;
    void command(int id, int code) override;
    LRESULT message(UINT message, WPARAM w, LPARAM l, bool& handled) override;
    int outputPages() const { return std::max(1, (static_cast<int>(devices_.size()) + slots - 1) / slots); }
    void showVolume();
    std::wstring usage() const;
};
}
