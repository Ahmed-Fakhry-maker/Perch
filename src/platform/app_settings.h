#pragma once
#include "windows_util.h"
#include "../application/focus_timer.h"

namespace dayapp {
struct CaptureShortcut { const wchar_t* name; UINT modifiers, key; };
inline const CaptureShortcut* captureShortcuts() {
    static const CaptureShortcut choices[]={
        {L"Off",0,0},{L"Ctrl+Alt+N",MOD_CONTROL|MOD_ALT,'N'},{L"Ctrl+Alt+Space",MOD_CONTROL|MOD_ALT,VK_SPACE},
        {L"Ctrl+Shift+Space",MOD_CONTROL|MOD_SHIFT,VK_SPACE},{L"Ctrl+Alt+K",MOD_CONTROL|MOD_ALT,'K'}};
    return choices;
}
constexpr int captureShortcutCount=5;

// Small interface choices, stored beside the database so portable copies keep their own.
class AppSettings {
    std::wstring file_;
    int read(const wchar_t* key,int fallback) const {return static_cast<int>(GetPrivateProfileIntW(L"Perch",key,fallback,file_.c_str()));}
    void write(const wchar_t* key,int value) const {
        if(!WritePrivateProfileStringW(L"Perch",key,number(value).c_str(),file_.c_str()))
            throw std::runtime_error("Could not save this setting. Check that your data folder is writable.");
    }
public:
    bool notch=true,notchPrayer=false;
    int shortcut=0,appearance=0; // 0 follows Windows, 1 light, 2 dark
    RECT windowPlace{};
    bool windowMaximized=false;
    FocusDurations focus;
    bool trayHintShown=false,importOffered=false,startupOffered=false;
    explicit AppSettings(const std::wstring& directory):file_(directory+L"\\settings.ini") {
        notch=read(L"Notch",1)!=0;
        notchPrayer=read(L"NotchPrayer",0)!=0;
        shortcut=read(L"CaptureShortcut",0);
        if(shortcut<0||shortcut>=captureShortcutCount)shortcut=0;
        focus.focus=FocusDurations::clamp(read(L"FocusMinutes",25));
        focus.rest=FocusDurations::clamp(read(L"BreakMinutes",5));
        focus.longRest=FocusDurations::clamp(read(L"LongBreakMinutes",15));
        appearance=read(L"Appearance",0);
        if(appearance<0||appearance>2)appearance=0;
        windowPlace={read(L"WindowLeft",0),read(L"WindowTop",0),read(L"WindowRight",0),read(L"WindowBottom",0)};
        windowMaximized=read(L"WindowMaximized",0)!=0;
        trayHintShown=read(L"TrayHintShown",0)!=0;
        importOffered=read(L"ImportOffered",0)!=0;
        startupOffered=read(L"StartupOffered",0)!=0;
    }
    void savePlacement() const {
        write(L"WindowLeft",windowPlace.left);write(L"WindowTop",windowPlace.top);write(L"WindowRight",windowPlace.right);write(L"WindowBottom",windowPlace.bottom);
        write(L"WindowMaximized",windowMaximized);
    }
    void save() const {
        write(L"Appearance",appearance);
        write(L"Notch",notch);write(L"NotchPrayer",notchPrayer);write(L"CaptureShortcut",shortcut);
        write(L"FocusMinutes",focus.focus);write(L"BreakMinutes",focus.rest);write(L"LongBreakMinutes",focus.longRest);
        write(L"TrayHintShown",trayHintShown);write(L"ImportOffered",importOffered);write(L"StartupOffered",startupOffered);
    }
};
}
