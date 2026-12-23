#pragma once
#include "responsive_layout.h"
#include <utility>
#include <vector>

namespace dayapp { namespace ui {
// Every tool is a panel inside the notch. The notch gives it a size, shows it and moves the keyboard to it.
constexpr UINT toolClosedMessage = WM_APP + 90;

inline HWND createTool(HWND parent, const wchar_t* name, const wchar_t* title, WNDPROC procedure, void* self) {
    auto instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = procedure; wc.hInstance = instance;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.lpszClassName = name;
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) throw std::runtime_error("Could not register this tool.");
    int dpi = windowDpi(parent);
    HWND tool = CreateWindowExW(WS_EX_CONTROLPARENT, name, title, WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS | WS_VSCROLL,
        0, 0, MulDiv(480, dpi, 96), MulDiv(480, dpi, 96), parent, nullptr, instance, self);
    if (!tool) throw std::runtime_error("Could not open this tool. Try again.");
    return tool;
}
// The header of a compact tool. By itself a tool shows its category and the tabs beside it. A tool that is not in the list
// of features, or that needs other tabs for a moment, answers this message with its own. The title is the window's text.
struct ToolHeader {
    std::vector<std::wstring> tabs; int chosen = -1;              // -1: none of them
    std::vector<std::pair<Icon, std::wstring>> buttons;           // beside the pin, from the right; two at most
};
constexpr UINT toolHeaderMessage = WM_APP + 92;                   // to the tool: l is a ToolHeader to fill; answer nonzero
constexpr UINT toolPickMessage = WM_APP + 93;                     // to the tool: w is the tab, or firstToolButton and up
constexpr UINT toolHeaderChanged = WM_APP + 94;                   // to the notch: l is the tool
constexpr UINT toolSayMessage = WM_APP + 95;                      // to the notch: l is the text, w nonzero for a problem
constexpr int firstToolButton = 100;
inline void headerChanged(HWND tool) { if (tool) SendMessageW(GetParent(tool), toolHeaderChanged, 0, reinterpret_cast<LPARAM>(tool)); }
// A short message, which takes the place of the tabs for a few seconds. Empty text takes it away.
inline void sayInNotch(HWND tool, const std::wstring& text, bool problem = false) {
    if (tool) SendMessageW(GetParent(tool), toolSayMessage, problem, reinterpret_cast<LPARAM>(text.c_str()));
}
// The notch answers by returning to the view the tool was opened from.
inline void closeTool(HWND tool) { PostMessageW(GetParent(tool), toolClosedMessage, 0, reinterpret_cast<LPARAM>(tool)); }
inline bool belongsTo(HWND tool, const MSG& message) { return tool && (message.hwnd == tool || IsChild(tool, message.hwnd)); }
// Escape and Enter belong to an open drop-down first.
inline bool droppedDown(HWND focus) {
    wchar_t name[40]{}; if (!focus) return false;
    GetClassNameW(focus, name, 40);
    if (!_wcsicmp(name, WC_COMBOBOXW)) return SendMessageW(focus, CB_GETDROPPEDSTATE, 0, 0) != 0;
    return !_wcsicmp(name, DATETIMEPICK_CLASSW) && SendMessageW(focus, DTM_GETMONTHCAL, 0, 0) != 0;
}
} }
