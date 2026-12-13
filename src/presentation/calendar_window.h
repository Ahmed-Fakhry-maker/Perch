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
    void show(HWND owner);
    void update();
    bool translate(MSG& message);
};
}
