#pragma once
#include "windows_util.h"
#include <memory>
#include <vector>

namespace dayapp {
struct Display {
    std::wstring name;
    int brightness = -1;           // percent
    bool builtIn = false;          // a laptop screen, set through Windows; others through the monitor (DDC/CI)
    unsigned minimum = 0, maximum = 100, order = 0;
};
enum class RadioKind { WiFi, Bluetooth };
struct Radio { RadioKind kind = RadioKind::WiFi; bool on = false, usable = true; std::wstring name; };
// What the worker last learned about the screens and radios.
struct QuickState {
    bool loaded = false;
    std::vector<Display> displays;
    std::vector<Radio> radios;
    std::wstring network; // "" when Wi-Fi is not connected
    int signal = 0;
    const Radio* radio(RadioKind kind) const { for (const auto& r : radios) if (r.kind == kind) return &r; return nullptr; }
};
// Screen brightness and the Wi-Fi and Bluetooth radios. Every call may be slow: call them from a
// Worker. Tests use a stand-in that remembers changes without making them.
class QuickControls {
public:
    virtual ~QuickControls() = default;
    virtual std::vector<Display> displays() = 0;
    virtual void setBrightness(const Display& display, int percent) = 0;
    virtual std::vector<Radio> radios() = 0;
    virtual void setRadio(RadioKind kind, bool on) = 0;
    virtual std::wstring wifiNetwork(int& signal) = 0; // "" when not connected; signal 0-100
};
std::unique_ptr<QuickControls> makeQuickControls(bool real);
}
