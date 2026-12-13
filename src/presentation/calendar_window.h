#pragma once
#include "../application/calendar_sync_service.h"
#include <memory>

namespace dayapp {
class CalendarWindow {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    explicit CalendarWindow(CalendarSyncService& service);
    ~CalendarWindow();
    // Creates the panel inside parent when needed. Returns the control that should have the keyboard.
    HWND show(HWND parent);
    HWND handle() const;
    void update();
    bool translate(MSG& message);
};
}
