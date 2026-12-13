#include "theme.h"

namespace dayapp { namespace ui {
void themeMenus(const Palette& palette) {
    // Exported by number only, from Windows 10 1903. Menus stay light on older versions.
    using Version=LONG (WINAPI*)(OSVERSIONINFOW*);
    auto version=reinterpret_cast<Version>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"RtlGetVersion"));
    OSVERSIONINFOW info{};info.dwOSVersionInfoSize=sizeof(info);
    if(!version||version(&info)||info.dwBuildNumber<18362)return;
    HMODULE library=GetModuleHandleW(L"uxtheme.dll");if(!library)return;
    auto mode=reinterpret_cast<int (WINAPI*)(int)>(GetProcAddress(library,MAKEINTRESOURCEA(135)));
    auto flush=reinterpret_cast<void (WINAPI*)()>(GetProcAddress(library,MAKEINTRESOURCEA(136)));
    if(mode)mode(palette.dark?2:palette.highContrast?0:3);
    if(flush)flush();
}
} }
