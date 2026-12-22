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
    bool notch=true,notchPrayer=false,notchMedia=true,notchFollow=true;
    int shortcut=0,appearance=2; // 0 follows Windows, 1 light, 2 dark
    bool longList=false;
    FocusDurations focus;
    bool importOffered=false,startupOffered=false;
    explicit AppSettings(const std::wstring& directory):file_(directory+L"\\settings.ini") {
        notch=read(L"Notch",1)!=0;
        notchPrayer=read(L"NotchPrayer",0)!=0;
        notchMedia=read(L"NotchMedia",1)!=0;
        notchFollow=read(L"NotchFollow",1)!=0;
        shortcut=read(L"CaptureShortcut",0);
        if(shortcut<0||shortcut>=captureShortcutCount)shortcut=0;
        focus.focus=FocusDurations::clamp(read(L"FocusMinutes",25));
        focus.rest=FocusDurations::clamp(read(L"BreakMinutes",5));
        focus.longRest=FocusDurations::clamp(read(L"LongBreakMinutes",15));
        // Until 1.2 "Appearance" colored the window and the notch was always dark. Only a chosen light theme carries over.
        appearance=read(L"Theme",read(L"Appearance",2)==1?1:2);
        if(appearance<0||appearance>2)appearance=2;
        longList=read(L"LongList",0)!=0;
        importOffered=read(L"ImportOffered",0)!=0;
        startupOffered=read(L"StartupOffered",0)!=0;
    }
    void save() const {
        write(L"Theme",appearance);write(L"LongList",longList);
        write(L"Notch",notch);write(L"NotchPrayer",notchPrayer);write(L"NotchMedia",notchMedia);write(L"NotchFollow",notchFollow);write(L"CaptureShortcut",shortcut);
        write(L"FocusMinutes",focus.focus);write(L"BreakMinutes",focus.rest);write(L"LongBreakMinutes",focus.longRest);
        write(L"ImportOffered",importOffered);write(L"StartupOffered",startupOffered);
    }
};
}
