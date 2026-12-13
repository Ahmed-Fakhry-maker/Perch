#pragma once
#include "../platform/windows_util.h"

namespace dayapp { namespace ui {
// Native modal dialog: standard focus, text selection, scrolling, Enter and Escape.
// Returns true only when Windows successfully displayed and dismissed the dialog.
bool showMessage(HWND owner, const std::wstring& caption, const std::wstring& heading,
                 const std::wstring& body, bool error = false);
bool confirmMessage(HWND owner, const std::wstring& caption, const std::wstring& heading,
                    const std::wstring& body,const std::wstring& action);
} }
