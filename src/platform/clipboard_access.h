#pragma once
#include "windows_util.h"
#include <memory>

namespace dayapp {
// Reads and writes the clipboard's text. Tests use a stand-in that never touches the real one.
class ClipboardAccess {
public:
    virtual ~ClipboardAccess() = default;
    // The text on the clipboard now. Empty when there is none, and when the app that copied it
    // asked clipboard tools to leave it alone, as password managers do; skipped is then true.
    virtual std::wstring text(HWND owner, bool& skipped) = 0;
    virtual bool setText(HWND owner, const std::wstring& text) = 0;
    // WM_CLIPBOARDUPDATE to window after each copy, while on.
    virtual bool listen(HWND window, bool on) = 0;
};
std::unique_ptr<ClipboardAccess> makeClipboardAccess(bool real);
}
