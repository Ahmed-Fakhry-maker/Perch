#pragma once
#include "../src/platform/windows_util.h"
#include <commctrl.h>
#include <string>
#include <vector>

// Every visible control lies inside its parent and none overlaps another. A control may sit wholly inside a card, which is
// a picture, or inside a text field with room for it. Returns how many were checked.
inline int checkControls(HWND content, const std::string& name, bool scrolls = false) {
    using dayapp::windowText;
    auto holds = [](HWND c) {
        wchar_t kind[40]{}; GetClassNameW(c, kind, 40);
        // A card that can be pressed may hold small buttons, which then come before it.
        if (!_wcsicmp(kind, L"Button") && (GetWindowLongPtrW(c, GWL_STYLE) & BS_TYPEMASK) == BS_OWNERDRAW) { RECT r{}; GetClientRect(c, &r); return r.bottom * 96 / static_cast<int>(GetDpiForWindow(c)) >= 90; }
        return !_wcsicmp(kind, L"Edit") || (!_wcsicmp(kind, L"Static") && (GetWindowLongPtrW(c, GWL_STYLE) & SS_TYPEMASK) == SS_OWNERDRAW);
    };
    auto pressable = [](HWND c) { wchar_t kind[40]{}; GetClassNameW(c, kind, 40); return !_wcsicmp(kind, L"Button"); };
    auto fail = [&](const char* what, HWND c) { throw std::runtime_error(name + ": " + what + ", id " + std::to_string(GetDlgCtrlID(c)) + " \"" + dayapp::toUtf8(windowText(c)) + "\""); };
    RECT client{}; GetClientRect(content, &client); std::vector<std::pair<HWND, RECT>> placed;
    for (HWND child = GetWindow(content, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        if (!IsWindowVisible(child)) continue;
        RECT r{}; GetWindowRect(child, &r); MapWindowPoints(nullptr, content, reinterpret_cast<POINT*>(&r), 2);
        if (r.left < 0 || r.right > client.right || (!scrolls && (r.top < 0 || r.bottom > client.bottom))) fail("a control is cut off", child);
        for (auto& other : placed) {
            RECT overlap{}; if (!IntersectRect(&overlap, &r, &other.second)) continue;
            if (!(EqualRect(&overlap, &r) && holds(other.first) && !pressable(other.first)) && !(EqualRect(&overlap, &other.second) && holds(child))) fail("controls overlap", child);
        }
        placed.push_back({child, r});
    }
    return static_cast<int>(placed.size());
}
