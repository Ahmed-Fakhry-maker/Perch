#include "../src/presentation/calendar_window.h"
#include "../src/presentation/local_calendar_window.h"
#include "../src/presentation/stopwatch_window.h"
#include "../src/presentation/power_window.h"
#include "../src/presentation/prayer_window.h"
#include "../src/presentation/message_dialog.h"
#include "../src/presentation/responsive_layout.h"
#include "../src/infrastructure/sqlite_repository.h"
#include "../src/platform/prayer_location.h"
#include "../src/platform/google_time.h"
#include <gdiplus.h>
#include <iostream>
#include <vector>

using namespace dayapp;
namespace {
int checks=0;
void expect(bool ok,const std::string& message){++checks;if(!ok)throw std::runtime_error(message);}
struct OfflineGateway : CalendarGateway {
    CalendarConnection authorize(const CalendarConfig&,const CalendarConnection&) override {return {};}
    CalendarResult synchronize(const CalendarConfig&,const CalendarWork&,std::int64_t) override {return {};}
    void disconnect(const CalendarConfig&,const CalendarConnection&) override {}
    void cancel() override {} void reset() override {}
    bool hasCredentials(const CalendarConfig&,const CalendarConnection&) override {return false;}
};
HWND ownWindow(const wchar_t* className) {
    HWND result=nullptr;
    for(HWND w=GetTopWindow(nullptr);w;w=GetWindow(w,GW_HWNDNEXT)) {
        if(GetWindowThreadProcessId(w,nullptr)!=GetCurrentThreadId())continue;
        wchar_t name[100]{};GetClassNameW(w,name,100);
        if(std::wstring(name)==className){expect(!result,"unique test window");result=w;}
    }
    expect(result!=nullptr,"test window exists");return result;
}
std::string describe(HWND child) {
    auto name=windowText(child);std::string text(name.begin(),name.end());return text+" #"+std::to_string(GetDlgCtrlID(child));
}
void check(HWND window,const char* name) {
    const int sizes[][2]={{1100,800},{800,500},{620,340},{440,310},{1100,800}};
    for(auto& size:sizes) {
        SetWindowPos(window,nullptr,0,0,size[0],size[1],SWP_NOZORDER|SWP_NOACTIVATE);
        RECT client{};GetClientRect(window,&client);
        std::vector<HWND> children;std::vector<RECT> bounds;
        for(HWND child=GetWindow(window,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)) {
            if(!IsWindowVisible(child))continue;
            RECT r{};GetWindowRect(child,&r);MapWindowPoints(nullptr,window,reinterpret_cast<POINT*>(&r),2);
            expect(r.right>r.left&&r.bottom>r.top,std::string(name)+": positive control size");
            expect(r.left>=0&&r.right<=client.right,std::string(name)+": horizontal overflow: "+describe(child));
            for(std::size_t i=0;i<children.size();++i) {
                RECT overlap{};
                expect(!IntersectRect(&overlap,&r,&bounds[i]),std::string(name)+": overlap: "+describe(child)+" / "+describe(children[i]));
            }
            children.push_back(child);bounds.push_back(r);
        }
        SendMessageW(window,WM_VSCROLL,SB_BOTTOM,0);
        int bottom=0;
        for(HWND child:children){RECT r{};GetWindowRect(child,&r);MapWindowPoints(nullptr,window,reinterpret_cast<POINT*>(&r),2);bottom=std::max(bottom,static_cast<int>(r.bottom));}
        expect(bottom<=client.bottom,std::string(name)+": bottom controls reachable");
        SendMessageW(window,WM_VSCROLL,SB_TOP,0);
    }
    ShowWindow(window,SW_HIDE);
}
std::string modalError;
void CALLBACK modalTest(HWND,UINT,UINT_PTR timer,DWORD) {
    KillTimer(nullptr,timer);
    HWND dialog=ownWindow(L"#32770");
    try {
        SetWindowPos(dialog,nullptr,0,0,420,310,SWP_NOZORDER|SWP_NOACTIVATE);
        RECT client{};GetClientRect(dialog,&client);
        HWND body=GetDlgItem(dialog,100),action=GetDlgItem(dialog,IDYES),cancel=GetDlgItem(dialog,IDCANCEL);
        RECT a{},b{};GetWindowRect(body,&a);GetWindowRect(action,&b);
        expect(a.bottom<b.top,"dialog body above actions");
        expect(cancel&&action,"confirmation actions exist");
    }catch(const std::exception& e){modalError=e.what();}
    EndDialog(dialog,IDCANCEL);
}
}
int main() {
    INITCOMMONCONTROLSEX init{sizeof(init),ICC_LISTVIEW_CLASSES|ICC_DATE_CLASSES|ICC_STANDARD_CLASSES};InitCommonControlsEx(&init);
    Gdiplus::GdiplusStartupInput startup;ULONG_PTR token=0;Gdiplus::GdiplusStartup(&token,&startup,nullptr);
    WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=DefWindowProcW;wc.lpszClassName=L"Perch.LayoutOwner";RegisterClassW(&wc);
    HWND owner=CreateWindowW(wc.lpszClassName,L"Layout test owner",WS_OVERLAPPEDWINDOW,0,0,800,600,nullptr,nullptr,wc.hInstance,nullptr);
    int result=0;
    try {
        SqliteRepository repository(L":memory:");
        CalendarSyncService service(repository,std::unique_ptr<CalendarGateway>(new OfflineGateway));
        GoogleClock clock(false);
        {CalendarWindow window(service);window.show(owner);check(ownWindow(L"Perch.Calendar"),"Google Calendar");}
        {StopwatchWindow window;window.show(owner);check(ownWindow(L"Perch.Stopwatch"),"Stopwatch");}
        {PowerWindow window;window.show(owner);check(ownWindow(L"Perch.PowerSchedule"),"Power schedule");}
        {LocalCalendarWindow window(clock);SYSTEMTIME now{};GetLocalTime(&now);window.show(owner,now,[](SYSTEMTIME){});check(ownWindow(L"Perch.LocalCalendar"),"Local calendar");}
        wchar_t temp[MAX_PATH]{},folder[MAX_PATH]{};GetTempPathW(MAX_PATH,temp);GetTempFileNameW(temp,L"tdl",0,folder);DeleteFileW(folder);CreateDirectoryW(folder,nullptr);
        {PrayerWindow window(clock,folder);window.show(owner);check(ownWindow(L"Perch.PrayerTimes"),"Prayer setup");}
        prayer::Preference pref;auto cities=prayer::findCities(L"Cairo");expect(!cities.empty(),"prayer fixture city");pref.city=cities.front();pref.reminderMinutes=0;
        auto file=std::wstring(folder)+L"\\prayer.ini";prayer::savePreference(file,pref);
        {PrayerWindow window(clock,folder);HWND sidebar=CreateWindowW(L"BUTTON",L"Prayer",WS_CHILD,0,0,100,30,owner,nullptr,wc.hInstance,nullptr);window.attach(sidebar);window.show(owner);check(ownWindow(L"Perch.PrayerTimes"),"Prayer timetable");DestroyWindow(sidebar);}
        DeleteFileW(file.c_str());RemoveDirectoryW(folder);
        SetTimer(nullptr,0,50,modalTest);ui::confirmMessage(owner,L"Resize check",L"Reset stopwatch and clear recorded laps?",L"A long message wraps within the body.\nThe body scrolls when the window is short.\nThe confirmation actions remain visible.",L"Reset stopwatch");
        expect(modalError.empty(),modalError);
        std::cout<<"PASS: "<<checks<<" window layout checks across five sizes, both prayer modes, and confirmation dialog.\n";
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';result=1;}
    DestroyWindow(owner);Gdiplus::GdiplusShutdown(token);return result;
}
