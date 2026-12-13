#pragma once
#include "calendar_sync.h"
#include "calendar_gateway.h"
#include "../platform/windows_util.h"
#include <memory>

namespace dayapp {
class CalendarSyncService {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    static constexpr UINT completedMessage=WM_APP+41;
    static constexpr UINT_PTR timerId=3;
    explicit CalendarSyncService(CalendarSyncRepository& repository,std::unique_ptr<CalendarGateway> gateway);
    ~CalendarSyncService();
    void attach(HWND owner);
    void changed();
    void tick();
    void completed();
    void connect();
    void setEnabled(bool enabled);
    void syncNow();
    void disconnect();
    void cancelConnect();
    bool busy() const;
    bool connecting() const;
    bool signedIn() const;
    std::wstring summary();
    CalendarSyncRepository& repository();
};
}
