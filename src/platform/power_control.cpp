#include "power_control.h"
#include <reason.h>

namespace dayapp {
namespace {
std::runtime_error failure(const char* operation, DWORD code) {
    return std::runtime_error(std::string(operation)+" (Windows error "+std::to_string(code)+"). Your Windows account must be allowed to shut down this computer.");
}
class ShutdownPrivilege {
    HANDLE token_ = nullptr;
    TOKEN_PRIVILEGES previous_{};
    bool changed_ = false;
public:
    ShutdownPrivilege() {
        if(!OpenProcessToken(GetCurrentProcess(),TOKEN_ADJUST_PRIVILEGES|TOKEN_QUERY,&token_))
            throw failure("Could not access shutdown permission",GetLastError());
        TOKEN_PRIVILEGES requested{}; requested.PrivilegeCount=1;
        if(!LookupPrivilegeValueW(nullptr,SE_SHUTDOWN_NAME,&requested.Privileges[0].Luid)) {
            DWORD error=GetLastError();CloseHandle(token_);throw failure("Could not find shutdown permission",error);
        }
        requested.Privileges[0].Attributes=SE_PRIVILEGE_ENABLED;
        DWORD size=sizeof(previous_);SetLastError(ERROR_SUCCESS);
        BOOL ok=AdjustTokenPrivileges(token_,FALSE,&requested,sizeof(previous_),&previous_,&size);
        DWORD error=GetLastError();
        if(!ok||error!=ERROR_SUCCESS) {
            CloseHandle(token_);throw failure("Shutdown permission is unavailable",error);
        }
        changed_=true;
    }
    ~ShutdownPrivilege() {
        if(changed_)AdjustTokenPrivileges(token_,FALSE,&previous_,0,nullptr,nullptr);
        if(token_)CloseHandle(token_);
    }
};
}
WindowsPowerGateway::~WindowsPowerGateway() { release(); }
void WindowsPowerGateway::prepare() {
    ShutdownPrivilege permission;
    HANDLE candidate=CreateMutexW(nullptr,FALSE,L"Local\\Perch.PowerSchedule");
    if(!candidate)throw failure("Could not reserve the power scheduler",GetLastError());
    DWORD result=WaitForSingleObject(candidate,0);
    if(result!=WAIT_OBJECT_0&&result!=WAIT_ABANDONED) {
        CloseHandle(candidate);
        throw std::runtime_error("Another Perch window already has a power schedule. Cancel it there first.");
    }
    reservation_=candidate;
}
void WindowsPowerGateway::release() noexcept {
    if(reservation_) { ReleaseMutex(reservation_);CloseHandle(reservation_);reservation_=nullptr; }
}
void WindowsPowerGateway::start(PowerAction action) {
    if(!reservation_)throw std::logic_error("Power scheduler is not reserved.");
    ShutdownPrivilege permission;
    // The supported OS exports this API, but older MinGW headers omit it.
    using InitiateFunction=BOOL (WINAPI*)(LPWSTR,LPWSTR,DWORD,BOOL,BOOL,DWORD);
    auto initiate=reinterpret_cast<InitiateFunction>(GetProcAddress(GetModuleHandleW(L"advapi32.dll"),"InitiateSystemShutdownExW"));
    if(!initiate)throw std::runtime_error("Windows shutdown scheduling is unavailable on this computer.");
    // Zero timeout suppresses the Windows warning. Force closes applications
    // with unsaved work, as requested; submit only at the scheduled time.
    if(!initiate(nullptr,nullptr,0,TRUE,action==PowerAction::Restart,
                                 SHTDN_REASON_MAJOR_APPLICATION|SHTDN_REASON_MINOR_OTHER|SHTDN_REASON_FLAG_PLANNED))
        throw failure("Windows could not start the power action",GetLastError());
}
}
