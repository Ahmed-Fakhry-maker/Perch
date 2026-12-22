#pragma once
#include "../domain/dock_model.h"
#include "windows_util.h"
#include <memory>

namespace dayapp {
// The programs and windows the dock shows, and what it can do with them.
class WindowList {
public:
    virtual ~WindowList() = default;
    virtual std::vector<WindowFacts> windows() = 0;              // top-level windows, front to back
    virtual std::wstring name(const std::wstring& path) = 0;     // the program's own name, or ""
    virtual HICON icon(const std::wstring& path, int size) = 0;  // the caller destroys it; nullptr when there is none
    virtual std::uintptr_t foreground() = 0;
    virtual std::wstring title(std::uintptr_t window) = 0;
    virtual void activate(std::uintptr_t window) = 0;            // restores it when minimized
    virtual void minimize(std::uintptr_t window) = 0;
    virtual void close(std::uintptr_t window) = 0;               // asks it to close, as its close button does
    virtual bool launch(const std::wstring& path) = 0;
    virtual bool real() const = 0;                               // only real windows have previews
};
// real: this computer's windows. Otherwise a stand-in with made-up programs, for tests.
std::unique_ptr<WindowList> makeWindowList(bool real);
}
