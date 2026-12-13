#pragma once
#include "../platform/windows_util.h"
#include "../application/task_service.h"
#include "../application/calendar_sync.h"
#include "../application/calendar_gateway.h"
#include <commctrl.h>
#include <memory>

namespace dayapp {
class MainWindow {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    MainWindow(TaskRepository& repository, CalendarSyncRepository& calendarRepository, std::wstring dataDirectory, std::unique_ptr<CalendarGateway> gateway, bool automaticPrayerStartup=false);
    ~MainWindow();
    HWND create(HINSTANCE instance, int showCommand);
    bool translate(MSG& message);
};
}
