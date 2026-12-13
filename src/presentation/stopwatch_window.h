#pragma once
#include "../platform/windows_util.h"
#include <cstdint>
#include <memory>

namespace dayapp {
class StopwatchWindow {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    StopwatchWindow();
    ~StopwatchWindow();
    // Creates the panel inside parent when needed. Returns the control that should have the keyboard.
    HWND show(HWND parent);
    HWND handle() const;
    bool translate(MSG& message);
    bool running() const;
    std::uint64_t elapsed() const;
};
}
