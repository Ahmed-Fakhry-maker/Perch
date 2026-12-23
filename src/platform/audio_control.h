#pragma once
#include "windows_util.h"
#include <memory>
#include <vector>

namespace dayapp {
struct AudioDevice { std::wstring id, name; bool isDefault = false; };
// The default speakers' volume and mute, the microphone's mute, and which output is the default.
// Tests use a stand-in that remembers changes without making them.
class AudioControl {
public:
    virtual ~AudioControl() = default;
    virtual bool available() = 0;             // a default output exists
    virtual int volume() = 0;                 // 0-100, -1 when unknown
    virtual void setVolume(int percent) = 0;
    virtual bool muted() = 0;
    virtual void setMuted(bool on) = 0;
    virtual bool hasMicrophone() = 0;
    virtual bool microphoneMuted() = 0;
    virtual void setMicrophoneMuted(bool on) = 0;
    virtual std::vector<AudioDevice> outputs() = 0;
    virtual bool canChooseOutput() = 0;       // false when Windows offers no way, then Sound settings
    virtual void chooseOutput(const std::wstring& id) = 0;
    // Posts message to window when another app or the keyboard changes the volume (wParam: percent,
    // lParam: muted), and when the default output changes (wParam: -1).
    virtual void watch(HWND window, UINT message) = 0;
    virtual void stopWatching() = 0;
    // The app using the microphone or the camera now, or "" when none. See appUsing.
    virtual std::wstring usedBy(bool camera) = 0;
    // Whether usedBy may answer differently than when this was last asked. Windows says when its
    // record of apps using the microphone and camera changes, so nothing is read while nothing does.
    virtual bool usageMayHaveChanged() = 0;
};
std::unique_ptr<AudioControl> makeAudioControl(bool real);
// Says when anything under a registry key changes, so what it holds is read only then.
class RegistryWatch {
public:
    RegistryWatch(HKEY root, const std::wstring& path);
    ~RegistryWatch();
    RegistryWatch(const RegistryWatch&) = delete;
    RegistryWatch& operator=(const RegistryWatch&) = delete;
    // True at first, after each change, and every time when Windows cannot say.
    bool changed();
private:
    void arm();
    HKEY key_ = nullptr; HANDLE changed_ = nullptr; bool armed_ = false;
};
// Whether an app is using the microphone or camera now, as Windows records for its own privacy
// icons, and which: "Zoom", or "" when none. Reading changes nothing.
std::wstring appUsing(const wchar_t* capability); // L"microphone" or L"webcam"
std::wstring appNameFromConsentKey(const std::wstring& key);
}
