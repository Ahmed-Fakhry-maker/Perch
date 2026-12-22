#pragma once
#include "panel.h"
#include "../platform/quick_controls.h"
#include <cstdint>
#include <functional>

namespace dayapp {
// Brightness for each screen, and the Wi-Fi and Bluetooth switches. Changes go to the worker
// through actions; its answers come back through update().
class QuickWindow : public ui::Panel {
public:
    struct Actions {
        std::function<void(const Display&, int)> brightness;
        std::function<void(RadioKind, bool)> radio;
    };
    explicit QuickWindow(Actions actions);
    void update(const QuickState& state);
    void report(const std::wstring& text, bool error) { say(text, error); }
    void focusRadio(RadioKind kind) { if (window_) SetFocus(kind == RadioKind::WiFi ? wifi_ : bluetooth_); }
private:
    enum { Slider = 1301, WiFi = 1320, Bluetooth, Airplane, BluetoothSettings };
    static constexpr int screens = 4;
    Actions actions_;
    QuickState state_;
    HWND title_ = nullptr, brightnessTitle_ = nullptr, waiting_ = nullptr, name_[screens]{}, slider_[screens]{}, level_[screens]{};
    HWND wirelessTitle_ = nullptr, wifi_ = nullptr, network_ = nullptr, bluetooth_ = nullptr, airplane_ = nullptr, bluetoothSettings_ = nullptr, status_ = nullptr;
    int shown_ = -1;
    std::uint64_t movedAt_[screens]{}; // a slider moved by hand keeps its place for a moment

    void build() override;
    int arrange(int width) override;
    HWND first() override;
    void opened() override { update(state_); }
    void command(int id, int code) override;
    LRESULT message(UINT message, WPARAM w, LPARAM l, bool& handled) override;
    int count() const { return std::min(screens, static_cast<int>(state_.displays.size())); }
};
}
