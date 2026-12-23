#pragma once
#include "windows_util.h"
#include <shellapi.h>
#include <vector>

namespace dayapp {
constexpr UINT trayMessage=WM_APP+70;
constexpr UINT restorePerchMessage=WM_APP+71;
constexpr UINT exitPerchCommand=6501;    // at once
constexpr UINT askToExitCommand=6502;    // asks first when something is running or unsaved

inline std::wstring startupCommand(const std::wstring& executable) {
    // Run entries are limited to 260 characters, including arguments.
    std::wstring command=L"\""+executable+L"\" --background";
    if(command.size()>260)throw std::runtime_error("The Perch path is too long to start with Windows. Move it to a shorter path.");
    return command;
}
inline std::wstring currentExecutable() {
    std::wstring path(32768,L'\0');
    DWORD length=GetModuleFileNameW(nullptr,&path[0],static_cast<DWORD>(path.size()));
    if(!length||length>=path.size())throw std::runtime_error("Could not find the Perch program file.");
    path.resize(length);return path;
}
// "Start with Windows" for this user. A copy only ever removes the entry that points to itself.
class StartupEntry {
    std::wstring keyPath_;
    static constexpr const wchar_t* valueName=L"Perch";
public:
    explicit StartupEntry(std::wstring keyPath=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"):keyPath_(std::move(keyPath)){}
    std::wstring command() const {
        wchar_t value[600]{};DWORD bytes=sizeof(value)-sizeof(wchar_t);
        return RegGetValueW(HKEY_CURRENT_USER,keyPath_.c_str(),valueName,RRF_RT_REG_SZ,nullptr,value,&bytes)==ERROR_SUCCESS?value:L"";
    }
    bool enabled(const std::wstring& executable) const {
        return !lstrcmpiW(command().c_str(),(L"\""+executable+L"\" --background").c_str());
    }
    void set(bool on,const std::wstring& executable) {
        if(!on&&!enabled(executable))return;
        std::wstring text=on?startupCommand(executable):L"";
        HKEY key=nullptr;
        LONG status=RegCreateKeyExW(HKEY_CURRENT_USER,keyPath_.c_str(),0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr);
        if(status==ERROR_SUCCESS) {
            status=on?RegSetValueExW(key,valueName,0,REG_SZ,reinterpret_cast<const BYTE*>(text.c_str()),static_cast<DWORD>((text.size()+1)*sizeof(wchar_t))):
                RegDeleteValueW(key,valueName);
            RegCloseKey(key);
        }
        if(status!=ERROR_SUCCESS)throw std::runtime_error("Could not change Start with Windows. Check your Windows startup permissions.");
    }
};

class TrayIcon {
    NOTIFYICONDATAW icon{};
    bool added=false;
    static constexpr std::size_t still=static_cast<std::size_t>(-1); // the program's own icon
    std::size_t shown=still;
    std::vector<HICON> frames;
public:
    ~TrayIcon(){remove();for(HICON frame:frames)if(frame)DestroyIcon(frame);}
    bool active()const{return added;}
    bool add(HWND window) {
        if(added)return true;
        icon={};icon.cbSize=sizeof(icon);icon.hWnd=window;icon.uID=1;
        icon.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP|NIF_SHOWTIP;icon.uCallbackMessage=trayMessage;
        icon.hIcon=LoadIconW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(1));
        if(!icon.hIcon)icon.hIcon=LoadIconW(nullptr,IDI_APPLICATION);
        lstrcpynW(icon.szTip,L"Perch",128);
        added=Shell_NotifyIconW(NIM_ADD,&icon)!=FALSE;
        if(added){icon.uVersion=NOTIFYICON_VERSION_4;Shell_NotifyIconW(NIM_SETVERSION,&icon);}
        return added;
    }
    // Shows one picture of a movement. Each is drawn the first time and kept.
    template<class Draw> void show(std::size_t frame,Draw draw) {
        if(!added||frame==shown)return;
        if(frames.size()<=frame)frames.resize(frame+1);
        if(!frames[frame])frames[frame]=draw();
        if(!frames[frame])return;
        shown=frame;icon.hIcon=frames[frame];
        auto flags=icon.uFlags;icon.uFlags=NIF_ICON;Shell_NotifyIconW(NIM_MODIFY,&icon);icon.uFlags=flags;
    }
    void remove(){if(added)Shell_NotifyIconW(NIM_DELETE,&icon);added=false;shown=still;}
    void shellRestarted(){remove();} // adding an icon that somehow survived would fail
};
}
