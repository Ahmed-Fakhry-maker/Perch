#pragma once
#include "windows_util.h"
#include <shellapi.h>
#ifndef NIN_SELECT
#define NIN_SELECT WM_USER
#define NIN_KEYSELECT (NIN_SELECT | 1)
#endif

namespace dayapp {
constexpr UINT prayerTrayMessage=WM_APP+70;
constexpr UINT restorePerchMessage=WM_APP+71;
constexpr UINT exitPerchCommand=6501;

inline std::wstring prayerStartupCommand(const std::wstring& executable) {
    // Run entries are limited to 260 characters, including arguments.
    std::wstring command=L"\""+executable+L"\" --background";
    if(command.size()>260)throw std::runtime_error("The Perch path is too long for automatic Adhan startup. Move it to a shorter path.");
    return command;
}

inline void registerPrayerStartup(bool enabled,const std::wstring& executable,
    const wchar_t* keyPath=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run") {
    std::wstring command=enabled?prayerStartupCommand(executable):L"";
    HKEY key=nullptr;
    LONG status=enabled?RegCreateKeyExW(HKEY_CURRENT_USER,keyPath,0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr):
        RegOpenKeyExW(HKEY_CURRENT_USER,keyPath,0,KEY_SET_VALUE,&key);
    if(!enabled&&status==ERROR_FILE_NOT_FOUND)return;
    if(status!=ERROR_SUCCESS)throw std::runtime_error("Could not update automatic Adhan startup. Check your Windows startup permissions.");
    if(enabled)status=RegSetValueExW(key,L"PerchPrayerReminders",0,REG_SZ,
        reinterpret_cast<const BYTE*>(command.c_str()),static_cast<DWORD>((command.size()+1)*sizeof(wchar_t)));
    else status=RegDeleteValueW(key,L"PerchPrayerReminders");
    RegCloseKey(key);
    if(status!=ERROR_SUCCESS&&!(status==ERROR_FILE_NOT_FOUND&&!enabled))
        throw std::runtime_error("Could not save automatic Adhan startup. Check your Windows startup permissions.");
}

class PrayerTray {
    NOTIFYICONDATAW icon{};
    bool added=false;
public:
    ~PrayerTray(){remove();}
    bool active()const{return added;}
    bool add(HWND window) {
        if(added)return true;
        icon={};icon.cbSize=sizeof(icon);icon.hWnd=window;icon.uID=1;
        icon.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;icon.uCallbackMessage=prayerTrayMessage;
        icon.hIcon=LoadIconW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(1));
        if(!icon.hIcon)icon.hIcon=LoadIconW(nullptr,IDI_APPLICATION);
        lstrcpynW(icon.szTip,L"Perch - Adhan reminders active",128);
        added=Shell_NotifyIconW(NIM_ADD,&icon)!=FALSE;
        if(added){icon.uVersion=NOTIFYICON_VERSION_4;Shell_NotifyIconW(NIM_SETVERSION,&icon);}
        return added;
    }
    void remove(){if(added)Shell_NotifyIconW(NIM_DELETE,&icon);added=false;}
    void shellRestarted(){added=false;}
    UINT menu(HWND window) {
        HMENU menu=CreatePopupMenu();
        if(!menu)return 0;
        AppendMenuW(menu,MF_STRING,1,L"Open Perch");
        AppendMenuW(menu,MF_STRING,2,L"Exit (pause Adhan until next launch)");
        SetMenuDefaultItem(menu,1,FALSE);
        POINT point{};GetCursorPos(&point);SetForegroundWindow(window);
        UINT result=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,point.x,point.y,0,window,nullptr);
        DestroyMenu(menu);PostMessageW(window,WM_NULL,0,0);return result;
    }
};
}
