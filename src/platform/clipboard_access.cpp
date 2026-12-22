#include "clipboard_access.h"

namespace dayapp {
namespace {
// Another app may hold the clipboard for a moment.
bool openClipboard(HWND owner) {
    for (int i = 0; i < 8; ++i) { if (OpenClipboard(owner)) return true; Sleep(15); }
    return false;
}
class RealClipboard : public ClipboardAccess {
    UINT exclude_ = RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing");
    UINT history_ = RegisterClipboardFormatW(L"CanIncludeInClipboardHistory");
    UINT ignore_ = RegisterClipboardFormatW(L"Clipboard Viewer Ignore");
public:
    std::wstring text(HWND owner, bool& skipped) override {
        skipped = (exclude_ && IsClipboardFormatAvailable(exclude_)) || (ignore_ && IsClipboardFormatAvailable(ignore_));
        std::wstring result;
        if (skipped || !IsClipboardFormatAvailable(CF_UNICODETEXT) || !openClipboard(owner)) return result;
        if (history_ && IsClipboardFormatAvailable(history_)) {
            // A zero here means "keep this out of clipboard history".
            HANDLE flag = GetClipboardData(history_);
            if (flag && GlobalSize(flag) >= sizeof(DWORD)) {
                auto value = static_cast<const DWORD*>(GlobalLock(flag));
                if (value) { skipped = *value == 0; GlobalUnlock(flag); }
            }
        }
        if (!skipped) {
            HANDLE data = GetClipboardData(CF_UNICODETEXT);
            if (data) {
                std::size_t size = GlobalSize(data) / sizeof(wchar_t);
                auto chars = static_cast<const wchar_t*>(GlobalLock(data));
                if (chars) {
                    std::size_t length = 0;
                    while (length < size && chars[length]) ++length;
                    result.assign(chars, length);
                    GlobalUnlock(data);
                }
            }
        }
        CloseClipboard();
        return result;
    }
    bool setText(HWND owner, const std::wstring& text) override {
        if (!openClipboard(owner)) return false;
        bool done = false;
        HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, (text.size() + 1) * sizeof(wchar_t));
        if (memory && EmptyClipboard()) {
            auto chars = static_cast<wchar_t*>(GlobalLock(memory));
            if (chars) {
                std::copy(text.begin(), text.end(), chars); chars[text.size()] = 0;
                GlobalUnlock(memory);
                done = SetClipboardData(CF_UNICODETEXT, memory) != nullptr;
            }
        }
        if (!done && memory) GlobalFree(memory); // the clipboard owns it only once set
        CloseClipboard();
        return done;
    }
    bool listen(HWND window, bool on) override { return on ? AddClipboardFormatListener(window) != FALSE : RemoveClipboardFormatListener(window) != FALSE; }
};
// Gives the same copies in turn, one private, so tests see every case without the real clipboard.
class StandInClipboard : public ClipboardAccess {
    int next_ = 0;
    std::wstring last_;
public:
    std::wstring text(HWND, bool& skipped) override {
        static const wchar_t* copies[] = {L"Stand-in copy one", L"Stand-in copy two,\r\nover two lines", nullptr, L"Stand-in copy one"};
        const wchar_t* copy = copies[next_++ % 4];
        skipped = copy == nullptr;
        return copy ? copy : L"";
    }
    bool setText(HWND, const std::wstring& text) override { last_ = text; return true; }
    bool listen(HWND, bool) override { return true; }
};
}
std::unique_ptr<ClipboardAccess> makeClipboardAccess(bool real) {
    if (real) return std::unique_ptr<ClipboardAccess>(new RealClipboard);
    return std::unique_ptr<ClipboardAccess>(new StandInClipboard);
}
}
