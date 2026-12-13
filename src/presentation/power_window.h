#pragma once
#include "../platform/windows_util.h"
#include <cstdint>
#include <memory>

namespace dayapp {
class PowerWindow {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    PowerWindow();
    ~PowerWindow();
    // Creates the panel inside parent when needed. Returns the control that should have the keyboard.
    HWND show(HWND parent);
    HWND handle() const;
    bool translate(MSG& message);
    void cancelForExit();
    bool scheduled() const;
    bool restart() const;
    std::int64_t due() const;
};
}
