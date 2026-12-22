#pragma once
#include "../platform/windows_util.h"
#include "../application/task_service.h"
#include "../application/calendar_sync.h"
#include "../application/calendar_gateway.h"
#include <commctrl.h>
#include <memory>

namespace dayapp {
class SqliteRepository;
struct AppOptions {
    bool installed=false;        // not portable and not a custom data folder: may start with Windows
    bool synchronizeClock=false; // tests never touch the network or the Windows clock
    bool readMedia=false;        // tests never read what is playing on this computer
    bool controlSystem=false;    // tests never change volume, brightness, radios or the taskbar, keep the PC awake or read the clipboard
    bool network=false;          // tests never ask for the weather, lyrics or updates
};
class MainWindow {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    MainWindow(SqliteRepository& repository, std::wstring dataDirectory, std::unique_ptr<CalendarGateway> gateway, AppOptions options = {});
    ~MainWindow();
    // Starts Perch behind the notch. In the background it waits closed; otherwise the notch opens.
    HWND create(HINSTANCE instance, bool background);
    bool translate(MSG& message);
};
}
