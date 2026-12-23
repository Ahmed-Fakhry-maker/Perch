#pragma once
#include "board.h"
#include "../platform/quick_controls.h"
#include <cstdint>
#include <functional>

namespace dayapp {
// Brightness for each screen. Changes go to the worker through change; its answers come back through update().
class QuickWindow : public ui::Board {
public:
    explicit QuickWindow(std::function<void(const Display&, int)> change);
    void update(const QuickState& state);
    void report(const std::wstring& text, bool error) { say(text, error); }
private:
    enum { Slider = 1301 };
    static constexpr int screens = 4;
    std::function<void(const Display&, int)> change_;
    QuickState state_;
    HWND card_[screens]{}, slider_[screens]{}, waiting_ = nullptr, more_ = nullptr;
    int shown_ = -1;
    std::uint64_t movedAt_[screens]{}; // a slider moved by hand keeps its place for a moment

    void make() override;
    Rows rows() const override { return {std::max(1, (count() + 1) / 2), 1}; }
    void compose(int from) override;
    HWND first() override { return count() ? slider_[0] : window_; }
    void opened() override { update(state_); }
    LRESULT message(UINT message, WPARAM w, LPARAM l, bool& handled) override;
    int count() const { return std::min(screens, static_cast<int>(state_.displays.size())); }
    int level(int screen) const { return static_cast<int>(SendMessageW(slider_[screen], TBM_GETPOS, 0, 0)); }
    void name(int screen);
};
// The Wi-Fi and Bluetooth switches, and the way to airplane mode.
class WirelessWindow : public ui::Board {
public:
    explicit WirelessWindow(std::function<void(RadioKind, bool)> change);
    void update(const QuickState& state);
    void report(const std::wstring& text, bool error) { say(text, error); }
    void focusRadio(RadioKind kind) { if (window_) SetFocus(radio_[kind == RadioKind::WiFi ? 0 : 1]); }
private:
    enum { WiFi = 1320, Bluetooth, Airplane, BluetoothSettings, NetworkSettings };
    std::function<void(RadioKind, bool)> change_;
    QuickState state_;
    HWND radio_[2]{}, airplane_ = nullptr, devices_ = nullptr, networks_ = nullptr;

    void make() override;
    Rows rows() const override { return {2, 1}; }
    void compose(int from) override;
    HWND first() override { return radio_[0]; }
    void opened() override { scrollTo(0); update(state_); }
    void command(int id, int code) override;
    static RadioKind kind(int i) { return i ? RadioKind::Bluetooth : RadioKind::WiFi; }
    bool on(int i) const { auto r = state_.radio(kind(i)); return r && r->on; }
    std::wstring line(int i) const;
};
}
