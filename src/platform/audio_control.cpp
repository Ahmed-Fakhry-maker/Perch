#include "audio_control.h"
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace dayapp {
namespace {
// Not in the Windows SDK: the interface Windows' own Sound settings use to choose the default
// device. It has been the same since Windows 7. If it is ever missing, Perch offers Sound settings.
MIDL_INTERFACE("f8679f50-850a-41cf-9c72-430f290290c8")
IPolicyConfig : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetMixFormat(PCWSTR, WAVEFORMATEX**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDeviceFormat(PCWSTR, INT, WAVEFORMATEX**) = 0;
    virtual HRESULT STDMETHODCALLTYPE ResetDeviceFormat(PCWSTR) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDeviceFormat(PCWSTR, WAVEFORMATEX*, WAVEFORMATEX*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetProcessingPeriod(PCWSTR, INT, PINT64, PINT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetProcessingPeriod(PCWSTR, PINT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetShareMode(PCWSTR, void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetShareMode(PCWSTR, void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPropertyValue(PCWSTR, const PROPERTYKEY&, PROPVARIANT*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPropertyValue(PCWSTR, const PROPERTYKEY&, PROPVARIANT*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(PCWSTR, ERole) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetEndpointVisibility(PCWSTR, INT) = 0;
};
const PROPERTYKEY friendlyName = {{0xa45c254e, 0xdf1c, 0x4efd, {0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0}}, 14}; // PKEY_Device_FriendlyName
const CLSID policyConfigClient = {0x870af99c, 0x171d, 0x4f9e, {0xaf, 0x0d, 0xe6, 0x3d, 0xf4, 0x0c, 0x2b, 0xc9}};
// Marks changes Perch makes, so they do not come back as a notch peek.
const GUID perchChange = {0x6f1d2c4e, 0x58a3, 0x4b7e, {0x9a, 0x51, 0x2d, 0x0c, 0x77, 0x3e, 0x41, 0x9b}};

void check(HRESULT result, const char* message) { if (FAILED(result)) throw std::runtime_error(message); }

// Hears volume changes and default-device changes on Windows' audio threads, and only posts.
class Listener : public IAudioEndpointVolumeCallback, public IMMNotificationClient {
    LONG references_ = 1;
    HWND window_; UINT message_;
public:
    Listener(HWND window, UINT message) : window_(window), message_(message) {}
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&references_); }
    ULONG STDMETHODCALLTYPE Release() override { auto left = InterlockedDecrement(&references_); if (!left) delete this; return left; }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (!out) return E_POINTER;
        if (id == __uuidof(IUnknown) || id == __uuidof(IAudioEndpointVolumeCallback)) *out = static_cast<IAudioEndpointVolumeCallback*>(this);
        else if (id == __uuidof(IMMNotificationClient)) *out = static_cast<IMMNotificationClient*>(this);
        else { *out = nullptr; return E_NOINTERFACE; }
        AddRef(); return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnNotify(PAUDIO_VOLUME_NOTIFICATION_DATA data) override {
        if (data && !IsEqualGUID(data->guidEventContext, perchChange))
            PostMessageW(window_, message_, static_cast<WPARAM>(data->fMasterVolume * 100 + .5f), data->bMuted ? 1 : 0);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR) override {
        if (flow == eRender && role == eConsole) PostMessageW(window_, message_, static_cast<WPARAM>(-1), 0);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }
};

class RealAudio : public AudioControl {
    ComPtr<IMMDeviceEnumerator> devices_;
    // Windows' record of which apps use the microphone or camera. Reading it looks through every app
    // that ever asked, so it is read only after Windows says it changed.
    RegistryWatch consent_{HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore"};
    ComPtr<IAudioEndpointVolume> watched_;
    Listener* listener_ = nullptr;
    HWND window_ = nullptr; UINT message_ = 0;
    ComPtr<IAudioEndpointVolume> endpoint(EDataFlow flow) {
        ComPtr<IMMDevice> device; ComPtr<IAudioEndpointVolume> volume;
        if (!devices_ || FAILED(devices_->GetDefaultAudioEndpoint(flow, eConsole, &device))) return nullptr;
        if (FAILED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(volume.GetAddressOf())))) return nullptr;
        return volume;
    }
    ComPtr<IAudioEndpointVolume> required(EDataFlow flow) {
        auto volume = endpoint(flow);
        if (!volume) throw std::runtime_error(flow == eRender ? "Windows has no sound output to control." : "Windows has no microphone to mute.");
        return volume;
    }
public:
    RealAudio() { CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices_)); }
    ~RealAudio() override { stopWatching(); }
    bool available() override { return endpoint(eRender) != nullptr; }
    int volume() override {
        auto v = endpoint(eRender); float level = 0;
        return v && SUCCEEDED(v->GetMasterVolumeLevelScalar(&level)) ? static_cast<int>(level * 100 + .5f) : -1;
    }
    void setVolume(int percent) override {
        percent = std::max(0, std::min(100, percent));
        check(required(eRender)->SetMasterVolumeLevelScalar(percent / 100.f, &perchChange), "Windows did not change the volume.");
    }
    bool muted() override { auto v = endpoint(eRender); BOOL on = FALSE; return v && SUCCEEDED(v->GetMute(&on)) && on; }
    void setMuted(bool on) override { check(required(eRender)->SetMute(on, &perchChange), "Windows did not change the sound."); }
    bool hasMicrophone() override { return endpoint(eCapture) != nullptr; }
    bool microphoneMuted() override { auto v = endpoint(eCapture); BOOL on = FALSE; return v && SUCCEEDED(v->GetMute(&on)) && on; }
    void setMicrophoneMuted(bool on) override { check(required(eCapture)->SetMute(on, &perchChange), "Windows did not change the microphone."); }
    std::vector<AudioDevice> outputs() override {
        std::vector<AudioDevice> list;
        ComPtr<IMMDeviceCollection> collection; ComPtr<IMMDevice> current; LPWSTR currentId = nullptr;
        if (!devices_ || FAILED(devices_->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &collection))) return list;
        if (SUCCEEDED(devices_->GetDefaultAudioEndpoint(eRender, eConsole, &current))) current->GetId(&currentId);
        UINT count = 0; collection->GetCount(&count);
        for (UINT i = 0; i < count && i < 32; ++i) {
            ComPtr<IMMDevice> device; ComPtr<IPropertyStore> properties; LPWSTR id = nullptr;
            if (FAILED(collection->Item(i, &device)) || FAILED(device->GetId(&id))) continue;
            AudioDevice entry; entry.id = id; entry.isDefault = currentId && !wcscmp(id, currentId);
            CoTaskMemFree(id);
            PROPVARIANT name; PropVariantInit(&name);
            if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &properties)) && SUCCEEDED(properties->GetValue(friendlyName, &name)) && name.vt == VT_LPWSTR)
                entry.name = name.pwszVal;
            PropVariantClear(&name);
            if (entry.name.empty()) entry.name = L"Speakers " + number(i + 1);
            list.push_back(entry);
        }
        if (currentId) CoTaskMemFree(currentId);
        return list;
    }
    bool canChooseOutput() override {
        ComPtr<IPolicyConfig> policy;
        return SUCCEEDED(CoCreateInstance(policyConfigClient, nullptr, CLSCTX_ALL, __uuidof(IPolicyConfig), reinterpret_cast<void**>(policy.GetAddressOf())));
    }
    void chooseOutput(const std::wstring& id) override {
        ComPtr<IPolicyConfig> policy;
        check(CoCreateInstance(policyConfigClient, nullptr, CLSCTX_ALL, __uuidof(IPolicyConfig), reinterpret_cast<void**>(policy.GetAddressOf())),
            "Windows does not let apps choose the sound output here. Use Sound settings.");
        for (ERole role : {eConsole, eMultimedia, eCommunications}) check(policy->SetDefaultEndpoint(id.c_str(), role), "Windows did not switch to that output.");
        if (window_) watch(window_, message_); // follow the new default
    }
    void watch(HWND window, UINT message) override {
        stopWatching();
        window_ = window; message_ = message;
        if (!devices_) return;
        listener_ = new Listener(window, message);
        devices_->RegisterEndpointNotificationCallback(listener_);
        watched_ = endpoint(eRender);
        if (watched_) watched_->RegisterControlChangeNotify(listener_);
    }
    void stopWatching() override {
        if (!listener_) return;
        if (watched_) watched_->UnregisterControlChangeNotify(listener_);
        if (devices_) devices_->UnregisterEndpointNotificationCallback(listener_);
        watched_.Reset(); listener_->Release(); listener_ = nullptr;
    }
    std::wstring usedBy(bool camera) override { return dayapp::appUsing(camera ? L"webcam" : L"microphone"); }
    bool usageMayHaveChanged() override { return consent_.changed(); }
};
// Remembers what it was told, so the tool behaves the same in tests without touching Windows.
class StandInAudio : public AudioControl {
    int volume_ = 40; bool muted_ = false, microphone_ = false; std::wstring output_ = L"stand-in-speakers";
public:
    bool available() override { return true; }
    int volume() override { return volume_; }
    void setVolume(int percent) override { volume_ = std::max(0, std::min(100, percent)); }
    bool muted() override { return muted_; }
    void setMuted(bool on) override { muted_ = on; }
    bool hasMicrophone() override { return true; }
    bool microphoneMuted() override { return microphone_; }
    void setMicrophoneMuted(bool on) override { microphone_ = on; }
    std::vector<AudioDevice> outputs() override {
        return {{L"stand-in-speakers", L"Speakers (stand-in)", output_ == L"stand-in-speakers"}, {L"stand-in-headphones", L"Headphones (stand-in)", output_ == L"stand-in-headphones"}};
    }
    bool canChooseOutput() override { return true; }
    void chooseOutput(const std::wstring& id) override { output_ = id; }
    void watch(HWND, UINT) override {}
    void stopWatching() override {}
    // A recorder only when a test asks for one, to see the privacy dot.
    std::wstring usedBy(bool camera) override {
        wchar_t value[8]{};
        return !camera && GetEnvironmentVariableW(L"PERCH_STANDIN_MICROPHONE", value, 8) ? L"Stand-in recorder" : L"";
    }
    bool usageMayHaveChanged() override { return true; }
};
bool active(HKEY root, const std::wstring& path, std::wstring& app) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, path.c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS) return false;
    bool found = false;
    for (DWORD index = 0; !found; ++index) {
        wchar_t name[512]{}; DWORD size = 512;
        if (RegEnumKeyExW(key, index, name, &size, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
        if (!_wcsicmp(name, L"NonPackaged")) continue;
        ULONGLONG start = 0, stop = 1; DWORD bytes = sizeof(start);
        bool started = RegGetValueW(key, name, L"LastUsedTimeStart", RRF_RT_REG_QWORD, nullptr, &start, &bytes) == ERROR_SUCCESS;
        bytes = sizeof(stop);
        bool stopped = RegGetValueW(key, name, L"LastUsedTimeStop", RRF_RT_REG_QWORD, nullptr, &stop, &bytes) == ERROR_SUCCESS;
        if (started && start && stopped && !stop) { found = true; app = appNameFromConsentKey(name); }
    }
    RegCloseKey(key);
    return found;
}
}
RegistryWatch::RegistryWatch(HKEY root, const std::wstring& path) {
    if (RegOpenKeyExW(root, path.c_str(), 0, KEY_NOTIFY, &key_) != ERROR_SUCCESS) key_ = nullptr;
    else changed_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
}
RegistryWatch::~RegistryWatch() {
    if (key_) RegCloseKey(key_); // ends a pending notice
    if (changed_) CloseHandle(changed_);
}
void RegistryWatch::arm() {
    ResetEvent(changed_);
    armed_ = RegNotifyChangeKeyValue(key_, TRUE, REG_NOTIFY_CHANGE_NAME | REG_NOTIFY_CHANGE_LAST_SET | REG_NOTIFY_THREAD_AGNOSTIC, changed_, TRUE) == ERROR_SUCCESS;
}
bool RegistryWatch::changed() {
    if (!changed_) return true;
    if (armed_ && WaitForSingleObject(changed_, 0) != WAIT_OBJECT_0) return false;
    arm(); // again before the caller reads, so a change made while it reads is not missed
    return true;
}
std::unique_ptr<AudioControl> makeAudioControl(bool real) {
    if (real) return std::unique_ptr<AudioControl>(new RealAudio);
    return std::unique_ptr<AudioControl>(new StandInAudio);
}
std::wstring appNameFromConsentKey(const std::wstring& key) {
    // Desktop apps: their path with # for \, such as C:#Program Files#Zoom#bin#Zoom.exe.
    // Store apps: their package family, such as Microsoft.WindowsCamera_8wekyb3d8bbwe.
    std::wstring name = key;
    auto hash = name.find_last_of(L'#');
    if (hash != std::wstring::npos) {
        name = name.substr(hash + 1);
        auto dot = name.find_last_of(L'.');
        if (dot != std::wstring::npos && dot > 0) name = name.substr(0, dot);
        return name.empty() ? L"An app" : name;
    }
    auto underscore = name.find(L'_');
    if (underscore != std::wstring::npos) name = name.substr(0, underscore);
    auto dot = name.find_last_of(L'.');
    if (dot != std::wstring::npos && dot + 1 < name.size()) name = name.substr(dot + 1);
    return name.empty() ? L"An app" : name;
}
std::wstring appUsing(const wchar_t* capability) {
    std::wstring base = std::wstring(L"Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\") + capability, app;
    if (active(HKEY_CURRENT_USER, base + L"\\NonPackaged", app) || active(HKEY_CURRENT_USER, base, app)) return app;
    return L"";
}
}
