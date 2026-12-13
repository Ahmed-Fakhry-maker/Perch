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
    void show(HWND owner);
    bool translate(MSG& message);
    bool running() const;
    bool hidden() const;
    std::uint64_t elapsed() const;
};
}
