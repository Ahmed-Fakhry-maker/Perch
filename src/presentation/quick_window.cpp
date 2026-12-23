#include "quick_window.h"
#include <commctrl.h>
#include <shellapi.h>

namespace dayapp {
using ui::Canvas; using ui::Icon; using ui::Type;
using Look = ui::Parts::Look;
QuickWindow::QuickWindow(std::function<void(const Display&, int)> change) : Board(L"Perch.Quick", L"Brightness"), change_(std::move(change)) {}
void QuickWindow::make() {
    for (int i = 0; i < screens; ++i) {
        slider_[i] = parts.slider(Slider + i, L"Brightness", 100); SendMessageW(slider_[i], TBM_SETLINESIZE, 0, 5);
        card_[i] = parts.picture(L"", [this, i](Canvas& c) {
            if (i >= count()) return;
            c.card(); c.icon(state_.displays[i].builtIn ? Icon::Brightness : Icon::Window, 16, 14, 22, c.accent());
            c.text(state_.displays[i].name, 48, 16, c.width - 70, Type::Small, c.muted());
            c.text(number(level(i)) + L"%", 200, 12, c.width - 14, Type::Large, c.text(), Canvas::Side::Right);
        });
    }
    waiting_ = parts.picture(L"", [this](Canvas& c) {
        c.card(); c.icon(Icon::Brightness, 16, 14, 20, c.accent());
        c.text(state_.loaded ? L"No screen here lets apps change its brightness" : L"Asking the screens\u2026", 46, 13, c.width - 14, Type::Body, c.text());
        if (state_.loaded) c.text(L"Monitors may need DDC/CI turned on in their own menu.", 16, 45, c.width - 14, Type::Small, c.muted());
    });
    more_ = parts.picture(L"Another monitor? It may need DDC/CI turned on in its own menu before apps can change its brightness.", [](Canvas& c) {
        c.card(); c.icon(Icon::Info, 16, 14, 20, c.accent());
        c.text(L"Another monitor?", 46, 13, c.width - 14, Type::Body, c.text());
        c.lines(L"It may need DDC/CI turned on in its own menu before apps can change its brightness.", 16, 45, c.width - 14, 2, 18, Type::Small, c.muted());
    });
}
void QuickWindow::compose(int from) {
    shown_ = count();
    if (!shown_) { put(waiting_, 0, 0, 720, 96); return; }
    for (int i = 0; i < 2; ++i) {
        int screen = from * 2 + i; double x = 364 * i;
        if (screen < shown_) { put(card_[screen], x, 0, 356, 96); put(slider_[screen], x + 48, 56, 260, 22); }
        else if (i) put(more_, x, 0, 356, 96);
    }
}
void QuickWindow::name(int screen) {
    parts.title(card_[screen], state_.displays[screen].name + L", " + number(level(screen)) + L"%"); parts.redraw(card_[screen]);
}
void QuickWindow::update(const QuickState& state) {
    state_ = state;
    if (!window_) return;
    if (count() != shown_) relayout();
    parts.title(waiting_, state_.loaded ? L"No screen here lets apps change its brightness. Monitors may need DDC/CI turned on in their own menu." : L"Asking the screens\u2026"); parts.redraw(waiting_);
    for (int i = 0; i < count(); ++i) {
        const auto& d = state_.displays[i];
        parts.title(slider_[i], d.name + L" brightness");
        // A slider being moved keeps the position under the pointer or keyboard.
        if (GetCapture() != slider_[i] && GetTickCount64() - movedAt_[i] > 2000) SendMessageW(slider_[i], TBM_SETPOS, TRUE, d.brightness);
        name(i);
    }
}
LRESULT QuickWindow::message(UINT message, WPARAM w, LPARAM l, bool& handled) {
    if (message == WM_HSCROLL) for (int i = 0; i < count(); ++i) {
        if (reinterpret_cast<HWND>(l) != slider_[i]) continue;
        handled = true; movedAt_[i] = GetTickCount64(); name(i);
        if (LOWORD(w) != TB_ENDTRACK) { state_.displays[i].brightness = level(i); change_(state_.displays[i], level(i)); }
        return 0;
    }
    return Board::message(message, w, l, handled);
}

WirelessWindow::WirelessWindow(std::function<void(RadioKind, bool)> change) : Board(L"Perch.Wireless", L"Wireless"), change_(std::move(change)) {}
std::wstring WirelessWindow::line(int i) const {
    auto r = state_.radio(kind(i));
    if (!state_.loaded) return L"One moment\u2026";
    if (!r) return L"Not on this computer";
    if (!r->usable) return L"Held off by airplane mode or a switch";
    if (!r->on) return L"Off";
    return i ? L"On" : state_.network.empty() ? L"Not connected" : L"Connected to " + state_.network;
}
void WirelessWindow::make() {
    const wchar_t* names[] = {L"Wi-Fi", L"Bluetooth"}; const Icon icons[] = {Icon::Wifi, Icon::Bluetooth};
    for (int i = 0; i < 2; ++i) radio_[i] = parts.press(WiFi + i, names[i], [this, i, names, icons](Canvas& c) {
        bool lit = on(i); c.card(lit);
        c.icon(icons[i], 16, 14, 22, lit ? c.accent() : c.muted()); c.toggle(c.width - 48.6, 15, lit);
        c.text(i ? L"Bluetooth" : L"Wi-Fi", 16, 45, c.width - 10, Type::Body, c.text()); c.text(line(i), 16, 67, c.width - 10, Type::Small, lit ? c.accent() : c.muted());
    });
    airplane_ = parts.press(Airplane, L"Airplane mode, opens Windows Settings", [](Canvas& c) {
        c.card(); c.icon(Icon::Airplane, 16, 14, 22, c.muted());
        c.text(L"Airplane mode", 16, 45, c.width - 10, Type::Body, c.text()); c.text(L"Opens Windows Settings", 16, 67, c.width - 10, Type::Small, c.muted());
    });
    devices_ = parts.card(BluetoothSettings, Icon::Bluetooth, L"Bluetooth devices", L"Opens Windows Settings");
    networks_ = parts.card(NetworkSettings, Icon::Wifi, L"Wi-Fi networks", L"Opens Windows Settings");
}
void WirelessWindow::compose(int from) {
    if (from) { put(networks_, 0, 0, 234.67, 44); put(devices_, 242.67, 0, 234.67, 44); return; }
    put(radio_[0], 0, 0, 234.67, 96); put(radio_[1], 242.67, 0, 234.67, 96); put(airplane_, 485.33, 0, 234.67, 96);
}
void WirelessWindow::update(const QuickState& state) {
    state_ = state;
    if (!window_) return;
    for (int i = 0; i < 2; ++i) {
        auto r = state_.radio(kind(i)); bool usable = r && r->usable;
        auto text = std::wstring(i ? L"Bluetooth" : L"Wi-Fi") + (on(i) ? L", on" : L", off"), more = line(i);
        if (more != L"On" && more != L"Off") text += L", " + more;
        if (!i && on(i) && state_.signal > 0 && !state_.network.empty()) text += L", signal " + number(state_.signal) + L"%";
        parts.title(radio_[i], text); parts.tip(radio_[i], more); parts.redraw(radio_[i]);
        if ((IsWindowEnabled(radio_[i]) != FALSE) != usable) { if (!usable && GetFocus() == radio_[i]) SetFocus(airplane_); EnableWindow(radio_[i], usable); }
    }
}
void WirelessWindow::command(int id, int code) {
    if (code != BN_CLICKED) return;
    if (id == WiFi || id == Bluetooth) {
        int i = id - WiFi; bool turnOn = !on(i);
        say(std::wstring(L"Turning ") + (i ? L"Bluetooth" : L"Wi-Fi") + (turnOn ? L" on\u2026" : L" off\u2026")); change_(kind(i), turnOn); return;
    }
    // Windows keeps airplane mode to itself, so this opens its page.
    auto page = id == Airplane ? L"ms-settings:network-airplanemode" : id == NetworkSettings ? L"ms-settings:network-wifi" : id == BluetoothSettings ? L"ms-settings:bluetooth" : nullptr;
    if (page && reinterpret_cast<INT_PTR>(ShellExecuteW(window_, L"open", page, nullptr, nullptr, SW_SHOWNORMAL)) <= 32) say(L"Windows did not open Settings.", true);
}
}
