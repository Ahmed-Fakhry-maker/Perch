#include "quick_window.h"
#include <commctrl.h>

namespace dayapp {
QuickWindow::QuickWindow(Actions actions) : Panel(L"Perch.Quick", L"Brightness and wireless"), actions_(std::move(actions)) {}

void QuickWindow::build() {
    INITCOMMONCONTROLSEX classes{sizeof(classes), ICC_BAR_CLASSES}; InitCommonControlsEx(&classes); // the sliders
    title_ = label(L"Brightness and wireless", Font::Title);
    brightnessTitle_ = label(L"Brightness", Font::Strong);
    waiting_ = label(L"", Font::Small);
    for (int i = 0; i < screens; ++i) {
        name_[i] = label(L"", Font::Small);
        slider_[i] = control(TRACKBAR_CLASSW, L"Brightness", Slider + i, WS_TABSTOP | TBS_HORZ | TBS_NOTICKS | TBS_DOWNISLEFT);
        SendMessageW(slider_[i], TBM_SETRANGE, TRUE, MAKELPARAM(0, 100));
        SendMessageW(slider_[i], TBM_SETPAGESIZE, 0, 10); SendMessageW(slider_[i], TBM_SETLINESIZE, 0, 5);
        level_[i] = label(L"", Font::Strong, SS_RIGHT);
    }
    wirelessTitle_ = label(L"Wireless", Font::Strong);
    wifi_ = check(L"Wi-Fi", WiFi, false);
    network_ = label(L"", Font::Small);
    bluetooth_ = check(L"Bluetooth", Bluetooth, false);
    airplane_ = button(L"Airplane mode", Airplane);
    bluetoothSettings_ = button(L"Bluetooth devices", BluetoothSettings);
    status_ = label(L"", Font::Small);
    useStatus(status_);
}
int QuickWindow::arrange(int width) {
    bool narrow = width < 460;
    int y = 8;
    place(title_, 0, y, width, 32); y += 42;
    place(brightnessTitle_, 0, y, width, 24); y += 30;
    int shown = count();
    shown_ = shown;
    if (!shown) { place(waiting_, 0, y, width, 40); y += 48; }
    for (int i = 0; i < shown; ++i) {
        place(name_[i], 0, y, width, 20); y += 22;
        place(slider_[i], 0, y, width - 70, 36); place(level_[i], width - 64, y, 64, 36); y += 44;
    }
    for (int i = 0; i < screens; ++i) for (HWND c : {name_[i], slider_[i], level_[i]}) ShowWindow(c, i < shown ? SW_SHOWNA : SW_HIDE);
    ShowWindow(waiting_, shown ? SW_HIDE : SW_SHOWNA);
    y += 8;
    place(wirelessTitle_, 0, y, width, 24); y += 30;
    place(wifi_, 0, y, width, 32); y += 34;
    place(network_, 0, y, width, 20); y += 30;
    place(bluetooth_, 0, y, width, 32); y += 42;
    if (narrow) { place(airplane_, 0, y, width, 36); y += 42; place(bluetoothSettings_, 0, y, width, 36); y += 46; }
    else { int half = (width - 12) / 2; place(airplane_, 0, y, half, 36); place(bluetoothSettings_, half + 12, y, half, 36); y += 46; }
    place(status_, 0, y, width, 40);
    return y + 44;
}
HWND QuickWindow::first() { return count() ? slider_[0] : IsWindowEnabled(wifi_) ? wifi_ : airplane_; }
void QuickWindow::update(const QuickState& state) {
    state_ = state;
    if (!window_) return;
    if (count() != shown_) relayout();
    setText(waiting_, !state_.loaded ? L"Asking the screens\u2026" : L"No screen here lets apps change its brightness. Monitors may need DDC/CI turned on in their own menu.");
    for (int i = 0; i < count(); ++i) {
        const auto& d = state_.displays[i];
        setText(name_[i], d.name);
        SetWindowTextW(slider_[i], (d.name + L" brightness").c_str());
        // A slider being moved keeps the position under the pointer or keyboard.
        if (GetCapture() != slider_[i] && GetTickCount64() - movedAt_[i] > 2000) SendMessageW(slider_[i], TBM_SETPOS, TRUE, d.brightness);
        setText(level_[i], number(static_cast<int>(SendMessageW(slider_[i], TBM_GETPOS, 0, 0))) + L"%");
    }
    const Radio* wifi = state_.radio(RadioKind::WiFi);
    const Radio* bluetooth = state_.radio(RadioKind::Bluetooth);
    EnableWindow(wifi_, wifi && wifi->usable); setChecked(wifi_, wifi && wifi->on);
    EnableWindow(bluetooth_, bluetooth && bluetooth->usable); setChecked(bluetooth_, bluetooth && bluetooth->on);
    std::wstring network;
    if (!state_.loaded) network = L"";
    else if (!wifi) network = L"This computer has no Wi-Fi.";
    else if (!wifi->usable) network = L"Wi-Fi is held off, by airplane mode or a switch on the computer.";
    else if (!wifi->on) network = L"Wi-Fi is off.";
    else if (state_.network.empty()) network = L"Not connected.";
    else network = L"Connected to " + state_.network + (state_.signal > 0 ? L", signal " + number(state_.signal) + L"%." : L".");
    setText(network_, network);
    SetWindowTextW(bluetooth_, bluetooth || !state_.loaded ? L"Bluetooth" : L"Bluetooth (not on this computer)");
}
LRESULT QuickWindow::message(UINT message, WPARAM w, LPARAM l, bool& handled) {
    handled = false;
    if (message != WM_HSCROLL) return 0;
    for (int i = 0; i < count(); ++i) {
        if (reinterpret_cast<HWND>(l) != slider_[i]) continue;
        handled = true;
        int position = static_cast<int>(SendMessageW(slider_[i], TBM_GETPOS, 0, 0));
        setText(level_[i], number(position) + L"%");
        movedAt_[i] = GetTickCount64();
        if (LOWORD(w) != TB_ENDTRACK) { state_.displays[i].brightness = position; actions_.brightness(state_.displays[i], position); }
        return 0;
    }
    return 0;
}
void QuickWindow::command(int id, int code) {
    if (code != BN_CLICKED) return;
    switch (id) {
    case WiFi:
        say(checked(wifi_) ? L"Turning Wi-Fi on\u2026" : L"Turning Wi-Fi off\u2026");
        actions_.radio(RadioKind::WiFi, checked(wifi_));
        return;
    case Bluetooth:
        say(checked(bluetooth_) ? L"Turning Bluetooth on\u2026" : L"Turning Bluetooth off\u2026");
        actions_.radio(RadioKind::Bluetooth, checked(bluetooth_));
        return;
    case Airplane:
    case BluetoothSettings: {
        // Windows keeps airplane mode to itself, so this opens its page.
        auto page = id == Airplane ? L"ms-settings:network-airplanemode" : L"ms-settings:bluetooth";
        auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(window_, L"open", page, nullptr, nullptr, SW_SHOWNORMAL));
        if (result <= 32) say(L"Windows did not open Settings.", true);
        return;
    }
    }
}
}
