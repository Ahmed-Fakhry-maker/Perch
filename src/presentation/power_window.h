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
    void show(HWND owner);
    bool translate(MSG& message);
    void cancelForExit();
    bool scheduled() const;
    bool restart() const;
    std::int64_t due() const;
};
}
