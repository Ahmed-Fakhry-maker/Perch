#include "../src/platform/prayer_background.h"
#include "../src/platform/prayer_location.h"
#include "../src/platform/task_time.h"
#include "../src/infrastructure/sqlite_repository.h"
#include "../src/presentation/window.h"
#include <gdiplus.h>
#include <iostream>

using namespace dayapp;
namespace {
int checks=0;
void expect(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
struct OfflineGateway : CalendarGateway {
    CalendarConnection authorize(const CalendarConfig&,const CalendarConnection&)override{return {};}
    CalendarResult synchronize(const CalendarConfig&,const CalendarWork&,std::int64_t)override{return {};}
    void disconnect(const CalendarConfig&,const CalendarConnection&)override{}
    void cancel()override{}void reset()override{}
    bool hasCredentials(const CalendarConfig&,const CalendarConnection&)override{return false;}
};
std::wstring readStartup(const std::wstring& path) {
    HKEY key=nullptr;
    if(RegOpenKeyExW(HKEY_CURRENT_USER,path.c_str(),0,KEY_QUERY_VALUE,&key)!=ERROR_SUCCESS)return {};
    wchar_t value[512]{};DWORD bytes=sizeof(value),type=0;
    auto result=RegQueryValueExW(key,L"PerchPrayerReminders",nullptr,&type,reinterpret_cast<BYTE*>(value),&bytes);
    RegCloseKey(key);
    if(result==ERROR_FILE_NOT_FOUND)return {};
    expect(result==ERROR_SUCCESS&&type==REG_SZ,"read startup registration");return value;
}
void registry() {
    auto path=L"Software\\Perch.BackgroundTests."+number(GetCurrentProcessId());
    try {
        registerPrayerStartup(false,L"",path.c_str());
        registerPrayerStartup(true,L"C:\\Apps with spaces\\Perch.exe",path.c_str());
        expect(readStartup(path)==L"\"C:\\Apps with spaces\\Perch.exe\" --background","quoted background launch");
        registerPrayerStartup(true,L"D:\\Moved\\Perch.exe",path.c_str());
        expect(readStartup(path)==L"\"D:\\Moved\\Perch.exe\" --background","refresh moved executable path");
        registerPrayerStartup(false,L"",path.c_str());
        expect(readStartup(path).empty(),"Off removes automatic startup");
        registerPrayerStartup(false,L"",path.c_str());
        bool rejected=false;
        try{prayerStartupCommand(std::wstring(260,L'x'));}catch(const std::exception&){rejected=true;}
        expect(rejected,"reject a startup command Windows cannot support");
    } catch(...) {RegDeleteKeyW(HKEY_CURRENT_USER,path.c_str());throw;}
    RegDeleteKeyW(HKEY_CURRENT_USER,path.c_str());
}
void CALLBACK dismissUnexpectedDialog(HWND,UINT,UINT_PTR,DWORD) {
    for(HWND w=GetTopWindow(nullptr);w;w=GetWindow(w,GW_HWNDNEXT)) {
        if(GetWindowThreadProcessId(w,nullptr)!=GetCurrentThreadId())continue;
        wchar_t name[32]{};GetClassNameW(w,name,32);
        if(std::wstring(name)==L"#32770")EndDialog(w,IDOK);
    }
}
void lifecycle(const std::wstring& directory) {
    auto matches=prayer::findCities(L"Cairo");expect(!matches.empty(),"test city exists");
    prayer::Preference preference;preference.city=matches.front();
    // Keep any due prayer acknowledged: lifecycle tests must not play audio.
    preference.reminders.delivered.fill(currentTime()+3*86400);
    prayer::savePreference(directory+L"\\prayer.ini",preference);
    for(int i=0;i<prayer::Count;++i)prayer::savePrayerDelivery(directory+L"\\prayer.ini",i,preference.reminders.delivered[i]);
    SqliteRepository repository(L":memory:");
    MainWindow app(repository,repository,directory,std::unique_ptr<CalendarGateway>(new OfflineGateway));
    HWND window=app.create(GetModuleHandleW(nullptr),SW_HIDE);
    expect(IsWindow(window)&&!IsWindowVisible(window),"background startup has no visible app window");
    SendMessageW(window,restorePerchMessage,0,0);
    expect(IsWindowVisible(window),"shortcut or tray restores background app");
    SendMessageW(window,WM_CLOSE,0,0);
    expect(IsWindow(window)&&!IsWindowVisible(window),"closing keeps Adhan process alive in tray");
    auto task=repository.insert(L"Disposable background task",currentTime()-10,0);
    UINT_PTR timer=SetTimer(nullptr,0,50,dismissUnexpectedDialog);
    SendMessageW(window,WM_TIMER,2,0);
    if(timer)KillTimer(nullptr,timer);
    expect(repository.get(task.id).reminderDeliveredAt==0,"task alerts stay paused while closed to Adhan tray");
    SendMessageW(window,RegisterWindowMessageW(L"TaskbarCreated"),0,0);
    SendMessageW(window,restorePerchMessage,0,0);
    expect(IsWindowVisible(window),"window can reopen after Explorer restarts");
    SendMessageW(window,WM_COMMAND,exitPerchCommand,0);
    expect(!IsWindow(window),"explicit tray exit ends background reminders");
}
}
int main() {
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_LISTVIEW_CLASSES|ICC_STANDARD_CLASSES|ICC_DATE_CLASSES};InitCommonControlsEx(&controls);
    Gdiplus::GdiplusStartupInput input;ULONG_PTR token=0;Gdiplus::GdiplusStartup(&token,&input,nullptr);
    wchar_t temporary[MAX_PATH]{};GetTempPathW(MAX_PATH,temporary);
    auto directory=std::wstring(temporary)+L"Perch.BackgroundTests."+number(GetCurrentProcessId());
    int result=0;
    try {ensureDirectory(directory);registry();lifecycle(directory);std::cout<<"Prayer background tests passed ("<<checks<<" checks).\n";}
    catch(const std::exception& error){std::cerr<<error.what()<<'\n';result=1;}
    DeleteFileW((directory+L"\\prayer.ini").c_str());RemoveDirectoryW(directory.c_str());
    Gdiplus::GdiplusShutdown(token);return result;
}
