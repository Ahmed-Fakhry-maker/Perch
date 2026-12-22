#include "quick_controls.h"
#include "system_library.h"
#include "winrt_wait.h"
#include <wbemidl.h>
#include <physicalmonitorenumerationapi.h>
#include <highlevelmonitorconfigurationapi.h>
#include <wlanapi.h>
#include <windows.devices.radios.h>
#include <algorithm>
#include <map>

using Microsoft::WRL::ComPtr;
namespace Radios = ABI::Windows::Devices::Radios;
namespace Foundation = ABI::Windows::Foundation;
namespace Collections = ABI::Windows::Foundation::Collections;

namespace dayapp {
namespace {
struct Text {
    BSTR value;
    explicit Text(const wchar_t* text) : value(SysAllocString(text)) {}
    ~Text() { SysFreeString(value); }
    Text(const Text&) = delete;
    Text& operator=(const Text&) = delete;
    operator BSTR() const { return value; }
};
// The built-in screen of a laptop, through Windows Management Instrumentation.
class BuiltIn {
    ComPtr<IWbemServices> services_;
    ComPtr<IWbemClassObject> first(const wchar_t* query) {
        ComPtr<IEnumWbemClassObject> found; ComPtr<IWbemClassObject> object; ULONG count = 0;
        if (!services_ || FAILED(services_->ExecQuery(Text(L"WQL"), Text(query), WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, &found))) return nullptr;
        if (FAILED(found->Next(3000, 1, &object, &count)) || !count) return nullptr;
        return object;
    }
public:
    BuiltIn() {
        ComPtr<IWbemLocator> locator;
        if (FAILED(CoCreateInstance(__uuidof(WbemLocator), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&locator)))) return;
        if (FAILED(locator->ConnectServer(Text(L"ROOT\\WMI"), nullptr, nullptr, nullptr, 0, nullptr, nullptr, &services_))) { services_.Reset(); return; }
        CoSetProxyBlanket(services_.Get(), RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr, RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);
    }
    int brightness() {
        auto object = first(L"SELECT CurrentBrightness FROM WmiMonitorBrightness WHERE Active=TRUE");
        VARIANT value; VariantInit(&value);
        int result = object && SUCCEEDED(object->Get(L"CurrentBrightness", 0, &value, nullptr, nullptr)) && value.vt == VT_UI1 ? value.bVal : -1;
        VariantClear(&value);
        return result;
    }
    void set(int percent) {
        auto object = first(L"SELECT * FROM WmiMonitorBrightnessMethods WHERE Active=TRUE");
        ComPtr<IWbemClassObject> type, definition, input;
        VARIANT path; VariantInit(&path);
        if (!object || FAILED(object->Get(L"__PATH", 0, &path, nullptr, nullptr)) || path.vt != VT_BSTR) {
            VariantClear(&path);
            throw std::runtime_error("Windows does not let apps change this screen's brightness.");
        }
        bool done = SUCCEEDED(services_->GetObject(Text(L"WmiMonitorBrightnessMethods"), 0, nullptr, &type, nullptr)) &&
            SUCCEEDED(type->GetMethod(L"WmiSetBrightness", 0, &definition, nullptr)) && SUCCEEDED(definition->SpawnInstance(0, &input));
        if (done) {
            VARIANT timeout; VariantInit(&timeout); timeout.vt = VT_I4; timeout.lVal = 0;
            VARIANT level; VariantInit(&level); level.vt = VT_UI1; level.bVal = static_cast<BYTE>(std::max(0, std::min(100, percent)));
            done = SUCCEEDED(input->Put(L"Timeout", 0, &timeout, 0)) && SUCCEEDED(input->Put(L"Brightness", 0, &level, 0)) &&
                SUCCEEDED(services_->ExecMethod(path.bstrVal, Text(L"WmiSetBrightness"), 0, nullptr, input.Get(), nullptr, nullptr));
        }
        VariantClear(&path);
        if (!done) throw std::runtime_error("Windows did not change the brightness.");
    }
};
// The names Windows shows in Display settings, by the screen's device name, such as \\.\DISPLAY1.
std::map<std::wstring, std::wstring> monitorNames() {
    std::map<std::wstring, std::wstring> names;
    UINT32 pathCount = 0, modeCount = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &pathCount, &modeCount) != ERROR_SUCCESS || !pathCount) return names;
    std::vector<DISPLAYCONFIG_PATH_INFO> paths(pathCount); std::vector<DISPLAYCONFIG_MODE_INFO> modes(modeCount);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &pathCount, paths.data(), &modeCount, modes.data(), nullptr) != ERROR_SUCCESS) return names;
    for (UINT32 i = 0; i < pathCount; ++i) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME source{}; source.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME; source.header.size = sizeof(source);
        source.header.adapterId = paths[i].sourceInfo.adapterId; source.header.id = paths[i].sourceInfo.id;
        DISPLAYCONFIG_TARGET_DEVICE_NAME target{}; target.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME; target.header.size = sizeof(target);
        target.header.adapterId = paths[i].targetInfo.adapterId; target.header.id = paths[i].targetInfo.id;
        if (DisplayConfigGetDeviceInfo(&source.header) == ERROR_SUCCESS && DisplayConfigGetDeviceInfo(&target.header) == ERROR_SUCCESS && target.monitorFriendlyDeviceName[0])
            names[source.viewGdiDeviceName] = target.monitorFriendlyDeviceName;
    }
    return names;
}
BOOL CALLBACK collect(HMONITOR monitor, HDC, LPRECT, LPARAM list) { reinterpret_cast<std::vector<HMONITOR>*>(list)->push_back(monitor); return TRUE; }
// Monitors that may answer DDC/CI, in a stable order, with their handles closed afterwards.
class Monitors {
    SystemLibrary dxva_{L"dxva2.dll"};
    decltype(&DestroyPhysicalMonitors) destroy_ = nullptr;
public:
    decltype(&GetMonitorBrightness) getBrightness = nullptr;
    decltype(&SetMonitorBrightness) setBrightness = nullptr;
    struct Monitor { HANDLE handle; std::wstring name; };
    std::vector<Monitor> all;
    std::vector<PHYSICAL_MONITOR> handles;
    Monitors() {
        auto count = dxva_.get<decltype(&GetNumberOfPhysicalMonitorsFromHMONITOR)>("GetNumberOfPhysicalMonitorsFromHMONITOR");
        auto list = dxva_.get<decltype(&GetPhysicalMonitorsFromHMONITOR)>("GetPhysicalMonitorsFromHMONITOR");
        destroy_ = dxva_.get<decltype(&DestroyPhysicalMonitors)>("DestroyPhysicalMonitors");
        getBrightness = dxva_.get<decltype(&GetMonitorBrightness)>("GetMonitorBrightness");
        setBrightness = dxva_.get<decltype(&SetMonitorBrightness)>("SetMonitorBrightness");
        if (!count || !list || !destroy_ || !getBrightness || !setBrightness) return;
        auto names = monitorNames();
        std::vector<HMONITOR> screens; EnumDisplayMonitors(nullptr, nullptr, collect, reinterpret_cast<LPARAM>(&screens));
        for (HMONITOR screen : screens) {
            DWORD n = 0;
            if (!count(screen, &n) || !n || n > 8) continue;
            std::vector<PHYSICAL_MONITOR> found(n);
            if (!list(screen, n, found.data())) continue;
            MONITORINFOEXW info{}; info.cbSize = sizeof(info); GetMonitorInfoW(screen, &info);
            auto known = names.find(info.szDevice);
            for (const auto& monitor : found) {
                handles.push_back(monitor);
                std::wstring name = n == 1 && known != names.end() ? known->second : monitor.szPhysicalMonitorDescription;
                all.push_back({monitor.hPhysicalMonitor, name});
            }
        }
    }
    ~Monitors() { if (destroy_ && !handles.empty()) destroy_(static_cast<DWORD>(handles.size()), handles.data()); }
    Monitors(const Monitors&) = delete;
    Monitors& operator=(const Monitors&) = delete;
};
// Network names are bytes, usually UTF-8. Anything else still shows, with replacement marks.
std::wstring networkName(const DOT11_SSID& ssid) {
    int length = static_cast<int>(std::min<ULONG>(ssid.uSSIDLength, DOT11_SSID_MAX_LENGTH));
    if (!length) return {};
    const char* bytes = reinterpret_cast<const char*>(ssid.ucSSID);
    int size = MultiByteToWideChar(CP_UTF8, 0, bytes, length, nullptr, 0);
    std::wstring name(static_cast<std::size_t>(std::max(size, 0)), L'\0');
    if (size) MultiByteToWideChar(CP_UTF8, 0, bytes, length, &name[0], size);
    return name;
}
class RealControls : public QuickControls {
    ComPtr<Radios::IRadioStatics> statics_;
    bool access_ = false;
    std::vector<ComPtr<Radios::IRadio>> list() {
        std::vector<ComPtr<Radios::IRadio>> result;
        if (!statics_ && FAILED(RoGetActivationFactory(Microsoft::WRL::Wrappers::HStringReference(RuntimeClass_Windows_Devices_Radios_Radio).Get(), IID_PPV_ARGS(&statics_)))) return result;
        ComPtr<Foundation::IAsyncOperation<Collections::IVectorView<Radios::Radio*>*>> operation;
        ComPtr<Collections::IVectorView<Radios::Radio*>> radios;
        if (FAILED(statics_->GetRadiosAsync(&operation)) || !waitFor(operation.Get(), radios.GetAddressOf()) || !radios) return result;
        unsigned count = 0; radios->get_Size(&count);
        for (unsigned i = 0; i < count && i < 16; ++i) { ComPtr<Radios::IRadio> radio; if (SUCCEEDED(radios->GetAt(i, &radio))) result.push_back(radio); }
        return result;
    }
public:
    std::vector<Display> displays() override {
        std::vector<Display> result;
        {
            BuiltIn screen;
            int level = screen.brightness();
            if (level >= 0) { Display d; d.name = L"Built-in display"; d.brightness = level; d.builtIn = true; result.push_back(d); }
        }
        Monitors monitors;
        for (unsigned i = 0; i < monitors.all.size(); ++i) {
            DWORD minimum = 0, current = 0, maximum = 0;
            if (!monitors.getBrightness(monitors.all[i].handle, &minimum, &current, &maximum) || maximum <= minimum) continue;
            Display d; d.order = i; d.minimum = minimum; d.maximum = maximum;
            d.brightness = static_cast<int>((std::min(std::max(current, minimum), maximum) - minimum) * 100 / (maximum - minimum));
            d.name = monitors.all[i].name;
            if (d.name.empty() || d.name == L"Generic PnP Monitor") d.name = L"Monitor " + number(i + 1);
            result.push_back(d);
        }
        return result;
    }
    void setBrightness(const Display& display, int percent) override {
        percent = std::max(0, std::min(100, percent));
        if (display.builtIn) { BuiltIn().set(percent); return; }
        Monitors monitors;
        if (display.order >= monitors.all.size() ||
            !monitors.setBrightness(monitors.all[display.order].handle, display.minimum + (display.maximum - display.minimum) * percent / 100))
            throw std::runtime_error("The monitor did not change its brightness. Some monitors turn DDC/CI off in their own menu.");
    }
    std::vector<Radio> radios() override {
        std::vector<Radio> result;
        for (auto& radio : list()) {
            Radios::RadioKind kind{}; Radios::RadioState state{}; HSTRING name = nullptr;
            if (FAILED(radio->get_Kind(&kind)) || (kind != Radios::RadioKind_WiFi && kind != Radios::RadioKind_Bluetooth)) continue;
            radio->get_State(&state);
            Radio r; r.kind = kind == Radios::RadioKind_WiFi ? RadioKind::WiFi : RadioKind::Bluetooth;
            r.on = state == Radios::RadioState_On; r.usable = state == Radios::RadioState_On || state == Radios::RadioState_Off;
            if (SUCCEEDED(radio->get_Name(&name)) && name) { r.name = fromHString(name); WindowsDeleteString(name); }
            result.push_back(r);
        }
        return result;
    }
    void setRadio(RadioKind kind, bool on) override {
        auto radios = list();
        if (!statics_) throw std::runtime_error("Windows did not list any radios.");
        if (!access_) {
            ComPtr<Foundation::IAsyncOperation<Radios::RadioAccessStatus>> request; Radios::RadioAccessStatus status{};
            if (FAILED(statics_->RequestAccessAsync(&request)) || !waitFor(request.Get(), &status) || status != Radios::RadioAccessStatus_Allowed)
                throw std::runtime_error("Windows does not let apps turn radios on or off. Allow it in Settings, Privacy, Radios.");
            access_ = true;
        }
        bool found = false;
        for (auto& radio : radios) {
            Radios::RadioKind k{};
            if (FAILED(radio->get_Kind(&k)) || k != (kind == RadioKind::WiFi ? Radios::RadioKind_WiFi : Radios::RadioKind_Bluetooth)) continue;
            found = true;
            ComPtr<Foundation::IAsyncOperation<Radios::RadioAccessStatus>> change; Radios::RadioAccessStatus status{};
            if (FAILED(radio->SetStateAsync(on ? Radios::RadioState_On : Radios::RadioState_Off, &change)) || !waitFor(change.Get(), &status) || status != Radios::RadioAccessStatus_Allowed)
                throw std::runtime_error(on ? "Windows did not turn it on. Airplane mode or a switch on the computer may hold it off." : "Windows did not turn it off.");
        }
        if (!found) throw std::runtime_error(kind == RadioKind::WiFi ? "This computer has no Wi-Fi." : "This computer has no Bluetooth.");
    }
    std::wstring wifiNetwork(int& signal) override {
        signal = 0;
        SystemLibrary wlan(L"wlanapi.dll");
        auto open = wlan.get<decltype(&WlanOpenHandle)>("WlanOpenHandle");
        auto close = wlan.get<decltype(&WlanCloseHandle)>("WlanCloseHandle");
        auto enumerate = wlan.get<decltype(&WlanEnumInterfaces)>("WlanEnumInterfaces");
        auto query = wlan.get<decltype(&WlanQueryInterface)>("WlanQueryInterface");
        auto release = wlan.get<decltype(&WlanFreeMemory)>("WlanFreeMemory");
        std::wstring name;
        HANDLE client = nullptr; DWORD version = 0;
        if (!open || !close || !enumerate || !query || !release || open(2, nullptr, &version, &client) != ERROR_SUCCESS) return name;
        PWLAN_INTERFACE_INFO_LIST interfaces = nullptr;
        if (enumerate(client, nullptr, &interfaces) == ERROR_SUCCESS && interfaces) {
            for (DWORD i = 0; i < interfaces->dwNumberOfItems && name.empty(); ++i) {
                if (interfaces->InterfaceInfo[i].isState != wlan_interface_state_connected) continue;
                DWORD size = 0; PWLAN_CONNECTION_ATTRIBUTES connection = nullptr; WLAN_OPCODE_VALUE_TYPE type{};
                if (query(client, &interfaces->InterfaceInfo[i].InterfaceGuid, wlan_intf_opcode_current_connection, nullptr, &size,
                        reinterpret_cast<PVOID*>(&connection), &type) == ERROR_SUCCESS && connection) {
                    name = networkName(connection->wlanAssociationAttributes.dot11Ssid);
                    signal = static_cast<int>(connection->wlanAssociationAttributes.wlanSignalQuality);
                    release(connection);
                }
                if (name.empty()) name = L"a network"; // Windows may keep the name from apps without location access
            }
            release(interfaces);
        }
        close(client, nullptr);
        return name;
    }
};
// Remembers what it was told, so the tool behaves the same in tests without touching Windows.
class StandInControls : public QuickControls {
    int builtIn_ = 70, monitor_ = 50; bool wifi_ = true, bluetooth_ = false;
public:
    std::vector<Display> displays() override {
        Display a; a.name = L"Built-in display (stand-in)"; a.brightness = builtIn_; a.builtIn = true;
        Display b; b.name = L"Monitor (stand-in)"; b.brightness = monitor_; b.order = 1;
        return {a, b};
    }
    void setBrightness(const Display& display, int percent) override { (display.builtIn ? builtIn_ : monitor_) = std::max(0, std::min(100, percent)); }
    std::vector<Radio> radios() override {
        Radio w; w.kind = RadioKind::WiFi; w.on = wifi_; w.name = L"Wi-Fi";
        Radio b; b.kind = RadioKind::Bluetooth; b.on = bluetooth_; b.name = L"Bluetooth";
        return {w, b};
    }
    void setRadio(RadioKind kind, bool on) override { (kind == RadioKind::WiFi ? wifi_ : bluetooth_) = on; }
    std::wstring wifiNetwork(int& signal) override { signal = wifi_ ? 80 : 0; return wifi_ ? L"Stand-in network" : L""; }
};
}
std::unique_ptr<QuickControls> makeQuickControls(bool real) {
    if (real) return std::unique_ptr<QuickControls>(new RealControls);
    return std::unique_ptr<QuickControls>(new StandInControls);
}
}
