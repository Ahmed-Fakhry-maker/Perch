#pragma once
#include "../platform/windows_util.h"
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
};
}
