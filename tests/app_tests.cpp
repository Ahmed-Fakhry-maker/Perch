// Runs the real notch, its tools and cards with disposable data. No network, clock or Run-key changes.
#include "../src/platform/app_settings.h"
#include "../src/platform/prayer_location.h"
#include "../src/platform/task_time.h"
#include "../src/platform/tray.h"
#include "../src/infrastructure/sqlite_repository.h"
#include "../src/presentation/window.h"
#include "../src/presentation/motion.h"
#include "../src/presentation/compact_layout.h"
#include "../src/presentation/tool_panel.h"
#include "../src/presentation/theme.h"
#include "fit.h"
#include "snapshot.h"
#include <gdiplus.h>
#include <functional>
#include <iostream>

using namespace dayapp;
namespace {
int checks=0;
void expect(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
HWND find(const wchar_t* className) {
    for(HWND w=GetTopWindow(nullptr);w;w=GetWindow(w,GW_HWNDNEXT)) {
        if(GetWindowThreadProcessId(w,nullptr)!=GetCurrentThreadId())continue;
        wchar_t name[100]{};GetClassNameW(w,name,100);
        if(std::wstring(name)==className&&IsWindowVisible(w))return w;
    }
    return nullptr;
}
void pump(MainWindow& app,int milliseconds) {
    auto end=GetTickCount64()+milliseconds;
    // A busy computer may draw late. Longer waits also let the current motion finish.
    while(GetTickCount64()<end||(milliseconds>=300&&!ui::Motion::shared().idle()&&GetTickCount64()<end+5000)) {
        MSG message{};
        while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)) {
            // The notch closes when another app is used. Someone working meanwhile must not stop these tests.
            if(message.message==WM_APP+1&&message.hwnd==find(L"Perch.Notch"))continue;
            if(!app.translate(message)){TranslateMessage(&message);DispatchMessageW(&message);}
        }
        Sleep(5);
    }
}
HWND panel(HWND notch,const wchar_t* className) {
    HWND tool=FindWindowExW(notch,nullptr,className,nullptr);return tool&&IsWindowVisible(tool)?tool:nullptr;
}
void click(HWND parent,int id){SendMessageW(parent,WM_COMMAND,MAKEWPARAM(id,BN_CLICKED),reinterpret_cast<LPARAM>(GetDlgItem(parent,id)));}
void startupEntry() {
    auto path=L"Software\\Perch.StartupTests."+number(GetCurrentProcessId());
    try {
        StartupEntry entry(path);auto mine=std::wstring(L"C:\\Apps with spaces\\Perch.exe"),other=std::wstring(L"D:\\Other\\Perch.exe");
        expect(!entry.enabled(mine),"off by default");
        entry.set(true,mine);expect(entry.command()==L"\"C:\\Apps with spaces\\Perch.exe\" --background"&&entry.enabled(mine),"quoted background launch");
        entry.set(false,other);expect(entry.enabled(mine),"another copy never removes this entry");
        entry.set(false,mine);expect(entry.command().empty(),"turning it off removes it");
        bool rejected=false;try{entry.set(true,std::wstring(260,L'x'));}catch(const std::exception&){rejected=true;}
        expect(rejected,"reject a command Windows cannot run");
    } catch(...) {RegDeleteKeyW(HKEY_CURRENT_USER,path.c_str());throw;}
    RegDeleteKeyW(HKEY_CURRENT_USER,path.c_str());
}
void checkFit(HWND content,const char* name){checks+=checkControls(content,name);}
bool hasText(HWND parent,const wchar_t* part) {
    for(HWND child=GetWindow(parent,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT))if(IsWindowVisible(child)&&windowText(child).find(part)!=std::wstring::npos)return true;
    return false;
}
// Runs SQL on the test database beside the app, to make a save fail on purpose.
void sql(const std::wstring& file,const char* text) {
    HMODULE module=LoadLibraryW(L"winsqlite3.dll");expect(module!=nullptr,"SQLite is part of Windows");
    auto open=reinterpret_cast<int(__stdcall*)(const void*,void**)>(GetProcAddress(module,"sqlite3_open16"));
    auto run=reinterpret_cast<int(__stdcall*)(void*,const char*,void*,void*,char**)>(GetProcAddress(module,"sqlite3_exec"));
    auto close=reinterpret_cast<int(__stdcall*)(void*)>(GetProcAddress(module,"sqlite3_close"));
    void* database=nullptr;bool done=!open(file.c_str(),&database)&&!run(database,text,nullptr,nullptr,nullptr);
    close(database);FreeLibrary(module);expect(done,"the test database accepts the change");
}
// The shortcut that starts a focus session.
void startFocus(HWND notch) {
    for(int i=0;i<2;++i)if(windowText(GetDlgItem(notch,3080+i))==L"Start Focus"){click(notch,3080+i);return;}
    expect(false,"the task view offers a focus session");
}
bool chosen(HWND notch,int id){return SendDlgItemMessageW(notch,id,BM_GETCHECK,0,0)==BST_CHECKED;}
// The search result that Enter opens.
HWND best(HWND notch) {
    HWND found=GetDlgItem(notch,LOWORD(SendMessageW(notch,DM_GETDEFID,0,0)));return found&&IsWindowVisible(found)?found:nullptr;
}
// The categories: every tile is in one place, and the keyboard reaches all of them.
void categories(MainWindow& application,HWND notch) {
    auto key=[&](HWND target,WPARAM code){PostMessageW(target,WM_KEYDOWN,code,0);pump(application,60);};
    click(notch,3002);pump(application,320);click(notch,3026);pump(application,320);
    const int tiles[]={5,6,4,5,7,6};
    for(int i=0;i<6;++i) {
        click(notch,3130+i);pump(application,200);
        expect(SendDlgItemMessageW(notch,3130+i,BM_GETCHECK,0,0)==BST_CHECKED,"the category is chosen");
        for(int tile=0;tile<7;++tile) {
            HWND control=GetDlgItem(notch,3100+tile);
            expect((IsWindowVisible(control)!=FALSE)==(tile<tiles[i])&&(tile>=tiles[i]||!windowText(control).empty()),"every tile is shown and named");
        }
        RECT r{};GetClientRect(notch,&r);expect(MulDiv(r.bottom,96,ui::windowDpi(notch))<=164,"the notch keeps its height");
        checkFit(notch,"category");
    }
    click(notch,3130);pump(application,200);SetFocus(GetDlgItem(notch,3130));
    key(GetFocus(),VK_RIGHT);expect(GetFocus()==GetDlgItem(notch,3131)&&windowText(GetDlgItem(notch,3100)).find(L"Focus")==0,"arrow keys change the category");
    key(GetFocus(),VK_DOWN);expect(GetFocus()==GetDlgItem(notch,3100),"and go down into its tiles");
    key(GetFocus(),VK_RIGHT);key(GetFocus(),VK_RIGHT);expect(GetFocus()==GetDlgItem(notch,3102),"and along them");
    key(GetFocus(),VK_RETURN);pump(application,320);expect(panel(notch,L"Perch.Stopwatch")!=nullptr,"Enter opens a tile");checkFit(notch,"tool");
    expect(SendDlgItemMessageW(notch,3152,BM_GETCHECK,0,0)==BST_CHECKED&&windowText(GetDlgItem(notch,3152))==L"Stopwatch","the tool's tab is chosen");
    click(notch,3153);pump(application,320);expect(panel(notch,L"Perch.LocalCalendar")&&!panel(notch,L"Perch.Stopwatch"),"a tab opens the tool beside it");
    click(notch,3031);pump(application,320);expect(!panel(notch,L"Perch.LocalCalendar")&&GetFocus()==GetDlgItem(notch,3103),"Back returns to the category, at the tool's tile");
    key(GetFocus(),VK_UP);expect(GetFocus()==GetDlgItem(notch,3131),"up returns to the tabs");
    key(GetFocus(),VK_ESCAPE);pump(application,320);expect(IsWindowVisible(GetDlgItem(notch,3006))&&!IsWindowVisible(GetDlgItem(notch,3131)),"Escape returns to the tasks");
    click(notch,3003);pump(application,320);
}
// The settings screens, through the tabs of their category.
void settingsScreens(MainWindow& application,HWND notch,const std::wstring& directory) {
    click(notch,3002);pump(application,320);click(notch,3026);pump(application,320);click(notch,3135);pump(application,200);snapshot(notch,L"category-settings");
    expect(windowText(GetDlgItem(notch,3101)).find(L" on")!=std::wstring::npos,"the tile says how many settings are on");
    const std::pair<const wchar_t*,const wchar_t*> screens[]={{L"General",L"Perch.GeneralSettings"},{L"Notch",L"Perch.NotchSettings"},{L"Reminders",L"Perch.ReminderSettings"},
        {L"Dock",L"Perch.DockSettings"},{L"Your data",L"Perch.DataSettings"},{L"About",L"Perch.About"}};
    click(notch,3100);pump(application,320);
    for(int i=0;i<6;++i) {
        if(i){click(notch,3150+i);pump(application,320);}
        HWND screen=panel(notch,screens[i].second);
        expect(screen&&windowText(GetDlgItem(notch,3150+i))==screens[i].first,"each settings screen has its tab");
        checkFit(notch,"settings");snapshot(notch,(L"settings-"+number(i+1)).c_str());
        for(int page=0;page<2;++page){PostMessageW(screen,WM_KEYDOWN,VK_NEXT,0);pump(application,60);checkFit(notch,"settings, further on");if(i==1||i==5)snapshot(notch,(L"settings-"+number(i+1)+L"-"+number(page+2)).c_str());}
    }
    click(notch,3150);pump(application,320);HWND screen=panel(notch,L"Perch.GeneralSettings");
    int look=AppSettings(directory).appearance;
    click(screen,541);pump(application,60);expect(AppSettings(directory).appearance==1&&chosen(screen,541)&&!chosen(screen,542),"the theme changes at once");
    snapshot(notch,L"settings-light");click(screen,540+look);pump(application,60);expect(AppSettings(directory).appearance==look,"and back");
    { // the old glass switch becomes the glass theme, once
        std::wstring old=directory+L"\\old-glass",ini=old+L"\\settings.ini";CreateDirectoryW(old.c_str(),nullptr);
        WritePrivateProfileStringW(L"Perch",L"Theme",L"2",ini.c_str());WritePrivateProfileStringW(L"Extras",L"DockGlass",L"1",ini.c_str());
        AppSettings carried(old);expect(carried.appearance==3,"a dark notch with the old glass switch on becomes the glass theme");
        carried.appearance=2;carried.save();
        expect(AppSettings(old).appearance==2&&GetPrivateProfileIntW(L"Extras",L"DockGlass",-1,ini.c_str())==-1,"and the old switch goes once a theme is saved");
        WritePrivateProfileStringW(L"Perch",L"Theme",L"1",ini.c_str());WritePrivateProfileStringW(L"Extras",L"DockGlass",L"1",ini.c_str());
        expect(AppSettings(old).appearance==1,"the light theme stays light");
        DeleteFileW(ini.c_str());RemoveDirectoryW(old.c_str());
    }
    { // settings saved with a backup come back the next time Perch starts, and the replaced ones are kept
        expect(settingsBesideBackup(L"C:\\b\\Perch backup 2026-12-30.db")==L"C:\\b\\Perch backup 2026-12-30.settings.ini"&&settingsBesideBackup(L"tasks-backup")==L"tasks-backup.settings.ini",
            "a backup's settings sit beside it");
        std::wstring dir=directory+L"\\restore",ini=dir+L"\\settings.ini";CreateDirectoryW(dir.c_str(),nullptr);
        expect(!applyWaitingSettings(dir),"nothing waits at first");
        WritePrivateProfileStringW(L"Perch",L"Theme",L"2",ini.c_str());
        WritePrivateProfileStringW(L"Perch",L"Theme",L"1",waitingSettings(dir).c_str());
        expect(applyWaitingSettings(dir)&&AppSettings(dir).appearance==1&&GetFileAttributesW(waitingSettings(dir).c_str())==INVALID_FILE_ATTRIBUTES,"the saved settings take their place once");
        expect(GetPrivateProfileIntW(L"Perch",L"Theme",0,(dir+L"\\settings-before-restore.ini").c_str())==2,"and the ones replaced are kept");
        for(auto name:{L"\\settings.ini",L"\\settings-before-restore.ini"})DeleteFileW((dir+name).c_str());
        RemoveDirectoryW(dir.c_str());
    }
    expect(!IsWindowEnabled(GetDlgItem(screen,503)),"a portable copy cannot start with Windows");
    click(notch,3151);pump(application,320);screen=panel(notch,L"Perch.NotchSettings");
    bool follow=AppSettings(directory).notchFollow;expect(chosen(screen,519)==follow,"a card shows its setting");
    click(screen,519);pump(application,60);expect(AppSettings(directory).notchFollow!=follow&&chosen(screen,519)!=follow&&windowText(notch)==L"Perch notch","it changes in place, without a message");
    click(screen,519);pump(application,60);expect(AppSettings(directory).notchFollow==follow,"and back");
    expect(!AppSettings(directory).notchHover&&chosen(screen,586)==false,"the notch opens on a click unless asked");
    click(screen,586);pump(application,60);expect(AppSettings(directory).notchHover&&chosen(screen,586),"opening on hover is a Notch setting, and it is remembered");
    click(screen,586);pump(application,60);expect(!AppSettings(directory).notchHover,"and off again");
    click(screen,1501);pump(application,320);expect(panel(notch,L"Perch.Weather")!=nullptr,"a setting that needs the weather opens it first");
    click(notch,3003);pump(application,320);
}
// Every feature, opened the way a person would.
void features(MainWindow& application,SqliteRepository& repository,HWND window,HWND notch,const std::wstring& directory) {
    auto open=[&]{for(int tries=0;tries<4&&(!tries||!IsWindowVisible(GetDlgItem(notch,3030)));++tries){click(notch,3002);pump(application,320);click(notch,3039);pump(application,320);}};
    auto key=[&](HWND target,WPARAM code){PostMessageW(target,WM_KEYDOWN,code,0);pump(application,60);};
    open();HWND finder=GetDlgItem(notch,3030);
    expect(IsWindowVisible(finder)!=FALSE,"the search opens");checkFit(notch,"search");
    const wchar_t* names[]={L"Today & overdue",L"Focus session",L"Stopwatch",L"File shelf",L"Calendar",L"Prayer times",L"Power schedule",L"New task",L"Theme",
        L"Back up tasks",L"General settings",L"Notch settings",L"Reminder settings",L"Your data",L"Low battery warnings",L"Surat Al-Kahf on Fridays",L"Microphone and camera dot",L"About & shortcuts",L"Quick capture",L"All tasks",L"Upcoming tasks",L"Important tasks",L"Completed tasks",L"Undo last change",L"Import tasks",
        L"Export to a spreadsheet",L"Open data folder",L"Dark theme",L"Light theme",L"Match Windows theme",L"Quick capture shortcut",L"Prayer time reminders",L"Next prayer in the notch",L"What's playing in the notch",L"Notch follows your screen",L"Open the notch on hover",L"Start with Windows",L"Hide the notch",L"Exit Perch"};
    for(auto name:names) {
        SetWindowTextW(finder,name);
        auto message="first result for \""+toUtf8(name)+"\" is \""+toUtf8(best(notch)?windowText(best(notch)):L"nothing")+"\"";
        expect(best(notch)&&windowText(best(notch)).find(name)==0,message.c_str());
    }
    SetWindowTextW(finder,L"t");pump(application,50);checkFit(notch,"results");
    SetWindowTextW(finder,L"nothing has this name");expect(!best(notch)&&!IsWindowVisible(GetDlgItem(notch,3120)),"no result");
    SetWindowTextW(finder,L"notch");auto first=windowText(GetDlgItem(notch,3122));
    expect(IsWindowVisible(GetDlgItem(notch,3161))!=FALSE,"longer results say how many there are");
    click(notch,3161);expect(windowText(GetDlgItem(notch,3122))!=first,"and show the next ones");
    SetFocus(finder);key(finder,VK_ESCAPE);expect(windowText(finder).empty()&&IsWindowVisible(finder),"Escape clears the search");
    SetWindowTextW(finder,L"prayer");key(finder,VK_DOWN);expect(GetFocus()==best(notch),"the arrow keys enter the results");
    key(GetFocus(),VK_RIGHT);expect(GetFocus()==GetDlgItem(notch,3122),"and move between the columns");
    key(GetFocus(),VK_UP);expect(GetFocus()==finder,"and back to the search box");
    SetWindowTextW(finder,L"");key(finder,VK_ESCAPE);pump(application,320);expect(IsWindowVisible(GetDlgItem(notch,3006))&&!IsWindowVisible(finder),"Escape returns to the tasks");
    click(notch,3003);pump(application,320);

    const std::pair<const wchar_t*,const wchar_t*> tools[]={{L"Focus session",L"Perch.Focus"},{L"Stopwatch",L"Perch.Stopwatch"},{L"Calendar",L"Perch.LocalCalendar"},{L"Prayer times",L"Perch.PrayerTimes"},
        {L"Power schedule",L"Perch.PowerSchedule"},{L"File shelf",L"Perch.Shelf"}};
    for(auto& tool:tools) {
        open();SetWindowTextW(finder,tool.first);SetFocus(finder);key(finder,VK_RETURN);pump(application,320);
        HWND opened=panel(notch,tool.second);
        expect(opened!=nullptr,"a tool opens inside the notch");
        expect(!IsWindowVisible(finder)&&IsWindowVisible(GetDlgItem(notch,3031)),"with a way back");checkFit(notch,"tool");checkFit(opened,"tool");snapshot(notch,tool.first);
        expect(opened==GetFocus()||IsChild(opened,GetFocus()),"and the keyboard goes to it");
        if(std::wstring(tool.second)==L"Perch.Shelf") {
            HWND share=nullptr;
            EnumChildWindows(opened,[](HWND c,LPARAM l)->BOOL{if(GetDlgCtrlID(c)==1007){*reinterpret_cast<HWND*>(l)=c;return FALSE;}return TRUE;},reinterpret_cast<LPARAM>(&share));
            expect(share&&windowText(share)==L"Share"&&!IsWindowEnabled(share),"the shelf can share chosen files, once some are chosen");
        }
        RECT inside{},outer{};GetWindowRect(opened,&inside);MapWindowPoints(nullptr,notch,reinterpret_cast<POINT*>(&inside),2);GetClientRect(notch,&outer);
        expect(MulDiv(inside.bottom-inside.top,96,ui::windowDpi(notch))==ui::compact::contentHeight&&inside.left>=0&&inside.right<=outer.right&&inside.bottom<=outer.bottom,"every tool has the same height, inside the notch");
        key(GetFocus(),VK_ESCAPE);pump(application,320);
        expect(!panel(notch,tool.second)&&IsWindowVisible(finder),"Escape returns to the search");
        SetWindowTextW(finder,tool.first);click(notch,GetDlgCtrlID(best(notch)));pump(application,320);expect(panel(notch,tool.second)!=nullptr,"a tool opens again");
        click(notch,3031);pump(application,320);expect(!panel(notch,tool.second),"Back does the same");
    }
    expect(!IsWindowVisible(window),"no other window is ever shown");
    SetWindowTextW(finder,L"light theme");click(notch,GetDlgCtrlID(best(notch)));pump(application,50);expect(AppSettings(directory).appearance==1,"light theme");
    SetWindowTextW(finder,L"dark theme");click(notch,GetDlgCtrlID(best(notch)));pump(application,50);
    expect(AppSettings(directory).appearance==2&&IsWindowVisible(finder)&&windowText(best(notch))==L"Dark theme, Current","a setting changes in place");
    SetWindowTextW(finder,L"match windows");click(notch,GetDlgCtrlID(best(notch)));pump(application,50);expect(AppSettings(directory).appearance==0,"and follows Windows again");

    auto prayerFile=directory+L"\\prayer.ini";int timing=prayer::loadPreference(prayerFile).reminderMinutes;
    SetWindowTextW(finder,L"prayer time reminders");click(notch,GetDlgCtrlID(best(notch)));pump(application,50);
    expect(timing&&!prayer::loadPreference(prayerFile).reminderMinutes&&windowText(best(notch))==L"Prayer time reminders, Off","prayer reminders turn off in one step");
    click(notch,GetDlgCtrlID(best(notch)));pump(application,50);
    expect(prayer::loadPreference(prayerFile).reminderMinutes==timing&&windowText(best(notch))==L"Prayer time reminders, On","and return with the same timing");

    auto wanted=repository.insert(L"Quarterly zebra report");
    SetWindowTextW(finder,L"zebra");expect(windowText(best(notch))==L"Quarterly zebra report","tasks are found too");
    click(notch,GetDlgCtrlID(best(notch)));pump(application,320);HWND editor=panel(notch,L"Perch.TaskEditor");
    expect(editor&&windowText(GetDlgItem(editor,901))==L"Quarterly zebra report","a found task opens with every detail");click(editor,910);pump(application,320);
    std::vector<TaskId> herd;for(int i=0;i<12;++i)herd.push_back(repository.insert(L"Zebra crossing "+number(i)).id);
    SetWindowTextW(finder,L"");SetWindowTextW(finder,L"zebra");expect(windowText(GetDlgItem(notch,3162))==L"1\u20132 of 13","long results say how many there are");checkFit(notch,"many results");
    auto shown=windowText(GetDlgItem(notch,3124));click(notch,3162);expect(windowText(GetDlgItem(notch,3162))==L"3\u20134 of 13"&&windowText(GetDlgItem(notch,3124))!=shown,"and show every match in turn");
    for(auto id:herd)repository.remove(id);
    click(notch,3003);pump(application,320);

    open();SetWindowTextW(finder,L"completed tasks");click(notch,GetDlgCtrlID(best(notch)));pump(application,320);
    int done=repository.counts().completed;
    expect(done>0&&chosen(notch,3144)&&!chosen(notch,3140),"lists open in the notch");checkFit(notch,"completed list");
    expect(windowText(GetDlgItem(notch,3050)).find(L"Reopen ")==0,"completed tasks can be reopened");
    click(notch,3050);pump(application,700);expect(repository.counts().completed==done-1,"reopened");
    click(notch,3003);pump(application,320);

    std::vector<TaskId> fillers;for(int i=0;i<10;++i)fillers.push_back(repository.insert(NewTask(L"Filler "+number(i))).id);
    click(notch,3002);pump(application,320);auto top=windowText(GetDlgItem(notch,3060)),second=windowText(GetDlgItem(notch,3061));
    HWND track=GetDlgItem(notch,3180);auto place=[&]{SCROLLINFO info{};info.cbSize=sizeof(info);info.fMask=SIF_ALL;GetScrollInfo(track,SB_CTL,&info);return info;};
    expect(IsWindowVisible(track)&&place().nPos==0&&place().nMax+1==repository.counts().active&&place().nPage==3,"longer lists show where they are");checkFit(notch,"long list");snapshot(notch,L"home-long");
    SendMessageW(notch,WM_MOUSEWHEEL,MAKEWPARAM(0,-WHEEL_DELTA),0);pump(application,50);expect(windowText(GetDlgItem(notch,3060))==second,"the wheel moves one task at a time");
    SendMessageW(notch,WM_VSCROLL,SB_PAGEDOWN,reinterpret_cast<LPARAM>(track));expect(place().nPos==4,"the track moves three");
    for(int i=0;i<40;++i)SendMessageW(notch,WM_VSCROLL,SB_LINEDOWN,reinterpret_cast<LPARAM>(track));
    expect(place().nPos==repository.counts().active-3&&IsWindowVisible(GetDlgItem(notch,3062)),"the end is full of tasks");
    SetFocus(GetDlgItem(notch,3060));for(int i=0;i<8;++i)key(GetFocus(),VK_PRIOR);
    expect(windowText(GetDlgItem(notch,3060))==top,"and back to the first");
    int before=repository.counts().all;SetFocus(GetDlgItem(notch,3060));key(GetFocus(),VK_DELETE);
    expect(repository.counts().all==before-1,"Delete removes a task");click(notch,3009);pump(application,50);expect(repository.counts().all==before,"Undo restores it");
    SetFocus(GetDlgItem(notch,3060));key(GetFocus(),VK_DOWN);expect(GetFocus()==GetDlgItem(notch,3061),"arrows move between tasks");
    key(GetFocus(),VK_DOWN);key(GetFocus(),VK_DOWN);expect(GetFocus()==GetDlgItem(notch,3062)&&place().nPos==1,"past the last one the list moves on");
    key(GetFocus(),VK_F2);pump(application,320);expect(panel(notch,L"Perch.TaskEditor")!=nullptr,"F2 edits");key(GetFocus(),VK_ESCAPE);pump(application,320);
    click(notch,3142);pump(application,200);expect(chosen(notch,3142)&&!chosen(notch,3140),"a tab changes the list");checkFit(notch,"upcoming");
    SetFocus(GetDlgItem(notch,3142));key(GetFocus(),VK_RIGHT);pump(application,200);expect(GetFocus()==GetDlgItem(notch,3143)&&chosen(notch,3143),"and so do the arrow keys");
    key(GetFocus(),VK_DOWN);expect(GetFocus()!=GetDlgItem(notch,3143),"down leaves the tabs");
    SetFocus(GetDlgItem(notch,3006));key(GetFocus(),VK_UP);expect(GetFocus()==GetDlgItem(notch,3143),"up returns to them");
    click(notch,3003);pump(application,320);click(notch,3002);pump(application,320);expect(chosen(notch,3140),"the next visit starts with every task");
    click(notch,3003);pump(application,320);
    repository.remove(wanted.id);for(auto id:fillers)repository.remove(id);
    while(HWND card=find(L"Perch.Card"))click(card,2100);
}
// Every detail of a task, edited inside the notch.
void editing(MainWindow& application,SqliteRepository& repository,HWND window,HWND notch) {
    auto key=[&](HWND target,WPARAM code){PostMessageW(target,WM_KEYDOWN,code,0);pump(application,60);};
    click(notch,3002);pump(application,320);HWND entry=GetDlgItem(notch,3006);
    expect(repository.counts().all==0||IsWindowVisible(entry),"tasks are open");
    click(notch,3007);pump(application,320);HWND editor=panel(notch,L"Perch.TaskEditor");
    expect(editor&&GetFocus()==GetDlgItem(editor,901),"the plus on an empty line starts a task with every detail");checkFit(notch,"editor");checkFit(editor,"new task");
    int before=repository.counts().all;
    click(editor,909);pump(application,50);expect(repository.counts().all==before&&panel(notch,L"Perch.TaskEditor"),"a task needs a name");
    SetDlgItemTextW(editor,901,L"Renew the licence");expect(windowText(GetDlgItem(editor,902))==L"Date, None"&&!IsWindowEnabled(GetDlgItem(editor,903))&&chosen(notch,3153),"no date unless wanted");snapshot(notch,L"editor-new");
    click(notch,3151);pump(application,320);expect(IsWindowEnabled(GetDlgItem(editor,903))&&IsWindowEnabled(GetDlgItem(editor,905))&&chosen(notch,3151),"a day opens time, reminder and repeat");checkFit(editor,"scheduled task");
    SendDlgItemMessageW(editor,904,CB_SETCURSEL,2,0);SendDlgItemMessageW(editor,905,CB_SETCURSEL,RepeatWeekly,0);click(editor,906);
    click(editor,902);pump(application,320);HWND calendar=panel(notch,L"Perch.LocalCalendar");
    expect(calendar&&!panel(notch,L"Perch.TaskEditor"),"the calendar opens for the date");
    key(GetFocus(),VK_ESCAPE);pump(application,320);expect(panel(notch,L"Perch.TaskEditor")&&windowText(GetDlgItem(editor,901))==L"Renew the licence","and returns with nothing lost");
    click(editor,902);pump(application,320);
    for(HWND child=GetWindow(calendar,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT))if(windowText(child)==L"Use this date"){click(calendar,GetDlgCtrlID(child));break;}
    pump(application,320);expect(panel(notch,L"Perch.TaskEditor")!=nullptr,"a chosen time returns to the task");
    click(editor,909);pump(application,320);
    auto saved=repository.page(Query{Filter::All,L"Renew the licence"},0,1).at(0);auto day=localTaskTime(saved.dueAt);
    expect(saved.starred&&saved.repeat==RepeatWeekly&&saved.reminderMinutes>0&&day.wHour==9&&saved.dueAt>currentTime(),"every detail is saved");
    expect(IsWindowVisible(entry)&&!panel(notch,L"Perch.TaskEditor"),"saving returns to the list");

    int row=0;while(row<3&&windowText(GetDlgItem(notch,3060+row)).find(L"Renew the licence")==std::wstring::npos)++row;expect(row<3,"it is listed");
    click(notch,3060+row);pump(application,320);expect(windowText(editor)==L"Edit task"&&windowText(GetDlgItem(editor,911))==L"Complete","a task opens with its details");checkFit(editor,"edit task");checkFit(notch,"edit task header");snapshot(notch,L"editor-edit");
    SetFocus(GetDlgItem(editor,902));auto dayText=windowText(GetDlgItem(editor,902));key(GetFocus(),VK_UP);expect(windowText(GetDlgItem(editor,902))!=dayText,"the up key takes the next day");key(GetFocus(),VK_DOWN);expect(windowText(GetDlgItem(editor,902))==dayText,"and down the one before");
    SetDlgItemTextW(editor,901,L"Renew the driving licence");SetFocus(GetDlgItem(editor,901));
    key(GetFocus(),VK_ESCAPE);expect(panel(notch,L"Perch.TaskEditor")!=nullptr,"the first Escape protects unsaved changes");
    click(notch,3003);pump(application,320);expect(!panel(notch,L"Perch.TaskEditor"),"the notch may close meanwhile");
    click(notch,3001);pump(application,320);expect(panel(notch,L"Perch.TaskEditor")&&windowText(GetDlgItem(editor,901))==L"Renew the driving licence","and opens where the work was left");
    click(notch,3153);click(editor,906);click(editor,909);pump(application,320);
    auto changed=repository.get(saved.id);expect(changed.title==L"Renew the driving licence"&&!changed.dueAt&&!changed.starred&&changed.repeat==RepeatNone,"every change is saved together");
    click(notch,3009);pump(application,50);auto back=repository.get(saved.id);
    expect(back.title==saved.title&&back.dueAt==saved.dueAt&&back.starred&&back.repeat==RepeatWeekly&&back.reminderMinutes==saved.reminderMinutes,"and one Undo restores them all");

    SetWindowTextW(entry,L"Meeting tomorrow at 3pm #important");SendMessageW(notch,WM_TIMER,4,0);pump(application,320);click(notch,3033);pump(application,320);
    expect(panel(notch,L"Perch.TaskEditor")&&windowText(GetDlgItem(editor,901))==L"Meeting"&&chosen(notch,3151)&&windowText(entry).empty(),"typed details move to the editor");
    SendMessageW(window,restorePerchMessage,0,0);pump(application,320);expect(panel(notch,L"Perch.TaskEditor")!=nullptr,"the tray returns to unsaved work");
    click(editor,910);pump(application,320);expect(!panel(notch,L"Perch.TaskEditor"),"Cancel discards it");

    auto openSaved=[&]{for(int i=0;i<3;++i)if(windowText(GetDlgItem(notch,3060+i)).find(L"Renew the licence")!=std::wstring::npos){click(notch,3060+i);break;}pump(application,320);expect(panel(notch,L"Perch.TaskEditor")!=nullptr,"open the saved task");};
    openSaved();click(notch,3170);pump(application,320);expect(windowText(GetDlgItem(panel(notch,L"Perch.Focus"),3020))==L"Start"&&hasText(panel(notch,L"Perch.Focus"),L"Renew the licence"),"focus starts from a task");key(GetFocus(),VK_ESCAPE);pump(application,320);
    openSaved();int all=repository.counts().all;click(editor,913);pump(application,320);expect(repository.counts().all==all-1&&IsWindowVisible(entry),"delete");
    click(notch,3009);pump(application,50);expect(repository.counts().all==all,"and undo");
    openSaved();click(editor,911);pump(application,320);expect(repository.get(saved.id).dueAt>saved.dueAt||repository.get(saved.id).completed||repository.counts().all>all,"completing a repeating task brings the next one");
    for(auto& task:repository.page(Query{Filter::All,L"Renew the"},0,20))repository.remove(task.id);
    click(notch,3003);pump(application,320);
}
void app(const std::wstring& directory) {
    auto matches=prayer::findCities(L"Cairo");expect(!matches.empty(),"test city exists");
    prayer::Preference preference;preference.city=matches.front();preference.kahf=false; // no extra card on Fridays
    // Keep any due prayer acknowledged: these tests must not play audio.
    prayer::savePreference(directory+L"\\prayer.ini",preference);
    for(int i=0;i<prayer::Count;++i)prayer::savePrayerDelivery(directory+L"\\prayer.ini",i,currentTime()+3*86400);
    SqliteRepository repository(directory+L"\\tasks.db");
    auto first=repository.insert(NewTask(L"Send the revised drawings",currentTime()+7200,-1,true));
    repository.insert(NewTask(L"Pick up coffee beans"));repository.insert(NewTask(L"Book a train to Alexandria"));repository.insert(NewTask(L"Call the bank"));
    MainWindow application(repository,directory);
    HWND window=application.create(GetModuleHandleW(nullptr),true);
    expect(IsWindow(window)&&!IsWindowVisible(window),"Perch starts without a window");
    pump(application,50);
    HWND notch=find(L"Perch.Notch");expect(notch!=nullptr,"the notch is available in the background");
    expect(windowText(GetDlgItem(notch,3001))==L"4 open, open","collapsed notch counts every open task and shows no title");
    expect(!IsWindowVisible(GetDlgItem(notch,3060)),"titles stay hidden while collapsed");
    checkFit(notch,"collapsed");

    click(notch,3002);pump(application,320);
    expect(IsWindowVisible(GetDlgItem(notch,3060))&&!windowText(GetDlgItem(notch,3060)).compare(0,25,L"Send the revised drawings"),"important task first");
    expect(IsWindowVisible(GetDlgItem(notch,3062))!=FALSE,"three rows");checkFit(notch,"tasks");snapshot(notch,L"home");
    {RECT size{};GetClientRect(notch,&size);expect(MulDiv(size.bottom,96,ui::windowDpi(notch))<=164,"the task view has the notch's one height");}
    HWND entry=GetDlgItem(notch,3006);
    // A save that fails keeps the text, says so, and works again with one more Enter.
    sql(directory+L"\\tasks.db","CREATE TRIGGER refuse BEFORE INSERT ON tasks BEGIN SELECT RAISE(ABORT,'The disk is full.'); END;");
    SetWindowTextW(entry,L"Call the printer");click(notch,3007);pump(application,50);snapshot(notch,L"home-not-saved");
    expect(windowText(entry)==L"Call the printer"&&!IsWindowVisible(GetDlgItem(notch,3080))&&repository.counts().active==4,"a failed save keeps the text and says so");checkFit(notch,"not saved");
    sql(directory+L"\\tasks.db","DROP TRIGGER refuse;");
    click(notch,3007);pump(application,50);expect(windowText(entry).empty()&&IsWindowVisible(GetDlgItem(notch,3080))&&repository.counts().active==5,"trying again saves it");
    click(notch,3009);pump(application,50);
    SetWindowTextW(entry,L"Plain errand");click(notch,3007);pump(application,320);
    expect(repository.counts().active==5&&windowText(entry).empty(),"plain text is saved literally and the entry clears");
    expect(IsWindowEnabled(GetDlgItem(notch,3009))!=FALSE,"undo is offered");
    click(notch,3009);pump(application,50);expect(repository.counts().active==4,"undo removes the captured task");

    SetWindowTextW(entry,L"Meeting tomorrow at 3pm #important");SendMessageW(notch,WM_TIMER,4,0);pump(application,320);
    expect(IsWindowVisible(GetDlgItem(notch,3010))&&IsWindowVisible(GetDlgItem(notch,3011))&&IsWindowVisible(GetDlgItem(notch,3012)),"time, importance and reminder chips");
    checkFit(notch,"capture");snapshot(notch,L"capture");
    click(notch,3012);click(notch,3017);pump(application,320);
    auto meeting=repository.page(Query{},0,1).front();
    expect(meeting.title==L"Meeting"&&meeting.starred&&meeting.reminderMinutes==0&&localTaskTime(meeting.dueAt).wHour==15,"reviewed capture is saved in one step");
    SetWindowTextW(entry,L"Meeting tomorrow at 3pm #important");click(notch,3017);pump(application,320);
    expect(IsWindowVisible(GetDlgItem(notch,3018))&&repository.counts().active==5,"a duplicate asks first");checkFit(notch,"duplicate");snapshot(notch,L"capture-duplicate");
    click(notch,3019);pump(application,320);expect(repository.counts().active==6,"add anyway");
    SetWindowTextW(entry,L"Lunch tomorrow");SendMessageW(notch,WM_TIMER,4,0);pump(application,320);checkFit(notch,"missing time");snapshot(notch,L"capture-missing");
    click(notch,3017);expect(repository.counts().active==6&&windowText(entry)==L"Lunch tomorrow","a missing time blocks saving and keeps the text");
    click(notch,3013);pump(application,50);expect(windowText(entry)==L"Lunch tomorrow 9:00","a suggestion completes the time");
    click(notch,3016);pump(application,320);expect(repository.findDuplicate(L"Lunch tomorrow 9:00",0)!=0,"keep original text saves every word");

    SetWindowTextW(entry,L"Draft that stays");pump(application,20);click(notch,3003);pump(application,320);
    expect(!IsWindowVisible(entry)&&windowText(entry)==L"Draft that stays","collapsing keeps the draft");
    SetWindowTextW(entry,L"");

    click(notch,3002);pump(application,320);startFocus(notch);pump(application,320);
    HWND focus=panel(notch,L"Perch.Focus");
    expect(focus&&IsWindowVisible(GetDlgItem(focus,3023))&&chosen(notch,3150)&&GetFocus()==GetDlgItem(focus,3020),"focus opens beside the other tools of the day");checkFit(notch,"focus tool");checkFit(focus,"focus setup");snapshot(notch,L"focus-ready");
    SetDlgItemTextW(focus,3023,L"0");click(focus,3020);pump(application,50);
    expect(windowText(GetDlgItem(focus,3020))==L"Start"&&windowText(notch)==L"Choose whole minutes from 1 to 120.","invalid minutes are refused");
    SetDlgItemTextW(focus,3023,L"29");SetFocus(GetDlgItem(focus,3023));PostMessageW(GetFocus(),WM_KEYDOWN,VK_UP,0);pump(application,50);
    expect(windowText(GetDlgItem(focus,3023))==L"30","the arrow keys change the minutes");click(focus,3020);pump(application,320);
    expect(windowText(GetDlgItem(focus,3020))==L"Pause"&&hasText(focus,L"30:00"),"focus starts");checkFit(focus,"focus");snapshot(notch,L"focus-running");
    click(focus,3020);expect(windowText(GetDlgItem(focus,3020))==L"Resume","pause");
    click(focus,3021);pump(application,50);expect(windowText(GetDlgItem(focus,3020))==L"Start next","skipping asks for the next session");checkFit(focus,"focus, between sessions");snapshot(notch,L"focus-next");
    click(focus,3020);click(focus,3020);
    click(notch,3003);pump(application,320);expect(windowText(GetDlgItem(notch,3001))==L"Paused, open","collapsed notch shows the session");
    click(notch,3001);pump(application,320);expect(panel(notch,L"Perch.Focus")!=nullptr,"and opens it");click(focus,3022);pump(application,50);expect(windowText(GetDlgItem(focus,3020))==L"Start","End returns to the start");
    click(notch,3003);pump(application,320);click(notch,3002);pump(application,320);
    expect(AppSettings(directory).focus.focus==30,"durations are remembered");
    click(notch,3050);pump(application,700);expect(repository.get(first.id).completed||repository.counts().completed==1,"a circle completes its task");
    click(notch,3003);pump(application,320);

    SendMessageW(window,restorePerchMessage,0,0);pump(application,320);
    expect(!IsWindowVisible(window)&&IsWindowVisible(entry),"the tray or shortcut opens the notch");click(notch,3003);pump(application,320);
    editing(application,repository,window,notch);

    // Appearance
    const int looks=ui::appearance();ui::appearance()=2;ui::Palette dark;dark.update();ui::appearance()=1;ui::Palette light;light.update();
    expect(light.highContrast||(dark.dark&&!light.dark&&GetRValue(dark.text)>GetRValue(dark.canvas)&&GetRValue(light.text)<GetRValue(light.canvas)),"both themes keep text readable");
    ui::appearance()=looks;

    // Motion ends at its target and then rests.
    {
        double start=ui::preciseNow(),last=0;int frames=0;
        ui::Motion::shared().run(&frames,[&]{++frames;last=std::min(1.,(ui::preciseNow()-start)/100);return last<1;});
        pump(application,300);expect(last==1&&frames>1&&!ui::Motion::shared().running(&frames),"an animation ends exactly once");
        int settled=frames;pump(application,60);expect(frames==settled,"nothing runs while idle");
    }
    SendMessageW(window,WM_CLOSE,0,0);expect(IsWindow(window)&&find(L"Perch.Notch"),"closing keeps the app and notch running");
    while(HWND card=find(L"Perch.Card"))click(card,2100);
    auto task=repository.insert(L"Background reminder",currentTime()-10,0);
    auto other=repository.insert(L"Second reminder",currentTime()-10,0);
    SendMessageW(window,WM_TIMER,2,0);
    HWND card=find(L"Perch.Card");expect(card!=nullptr,"task reminders work while the notch is closed");
    expect(!repository.get(task.id).reminderDeliveredAt,"unanswered reminders survive an exit");
    expect(GetForegroundWindow()!=card,"cards do not take focus");
    int shown=0;for(HWND w=GetTopWindow(nullptr);w;w=GetWindow(w,GW_HWNDNEXT)){wchar_t name[40]{};GetClassNameW(w,name,40);if(GetWindowThreadProcessId(w,nullptr)==GetCurrentThreadId()&&IsWindowVisible(w)&&std::wstring(name)==L"Perch.Card")++shown;}
    expect(shown==2,"one reminder never blocks another");
    for(int i=0;i<2;++i){card=find(L"Perch.Card");click(card,windowText(card).find(L"Background")!=std::wstring::npos?2101:2100);}
    expect(repository.get(task.id).snoozeUntil>currentTime()&&repository.get(other.id).completed,"snooze and done");
    expect(!find(L"Perch.Card"),"answered cards close");
    categories(application,find(L"Perch.Notch"));
    settingsScreens(application,find(L"Perch.Notch"),directory);
    features(application,repository,window,find(L"Perch.Notch"),directory);
    SendMessageW(window,RegisterWindowMessageW(L"TaskbarCreated"),0,0);
    // Hidden on purpose: still one click on the tray icon away.
    click(notch,3002);pump(application,320);click(notch,3039);pump(application,320);SetDlgItemTextW(notch,3030,L"hide the notch");click(notch,GetDlgCtrlID(best(notch)));pump(application,320);
    expect(!find(L"Perch.Notch")&&!AppSettings(directory).notch,"the notch can be hidden");
    SendMessageW(window,restorePerchMessage,0,0);pump(application,320);notch=find(L"Perch.Notch");expect(notch&&IsWindowVisible(GetDlgItem(notch,3006)),"the tray still opens everything");
    checkFit(notch,"back again");
    // A running focus session must be confirmed before the Exit button ends anything.
    startFocus(notch);pump(application,320);focus=panel(notch,L"Perch.Focus");click(focus,3020);pump(application,320);
    click(notch,3031);pump(application,320);click(notch,3039);pump(application,320);SetDlgItemTextW(notch,3030,L"exit perch");
    click(notch,GetDlgCtrlID(best(notch)));pump(application,400);
    HWND question=panel(notch,L"Perch.Exit");
    expect(question&&IsWindow(window)&&GetFocus()==GetDlgItem(question,1901)&&windowText(GetDlgItem(question,1902)).find(L"Exit and stop")==0,"Exit asks first while focus runs");
    checkFit(notch,"exit");snapshot(notch,L"exit");
    click(question,1901);pump(application,400);expect(IsWindow(window)&&!panel(notch,L"Perch.Exit"),"and staying keeps Perch open");
    // The header's own Exit button, at the far right beside Collapse, asks the same question.
    {RECT quit{},collapse{};HWND exit=GetDlgItem(notch,3027);GetWindowRect(exit,&quit);GetWindowRect(GetDlgItem(notch,3003),&collapse);
     expect(IsWindowVisible(exit)&&windowText(exit)==L"Exit Perch"&&quit.left>collapse.left,"the header has an Exit button right of Collapse");}
    click(notch,3027);pump(application,400);question=panel(notch,L"Perch.Exit");expect(question&&IsWindow(window),"and it asks first too");snapshot(notch,L"exit-button");
    click(question,1901);pump(application,400);expect(IsWindow(window)&&!panel(notch,L"Perch.Exit"),"staying again keeps Perch open");
    click(focus,3022);pump(application,320);
    // Nothing to do yet, with long and Arabic titles after it.
    for(auto& kept:repository.page(Query{},0,200))repository.remove(kept.id);
    SendMessageW(window,restorePerchMessage,0,0);pump(application,320);notch=find(L"Perch.Notch");
    click(notch,3141);click(notch,3140);pump(application,200);
    expect(!IsWindowVisible(GetDlgItem(notch,3060))&&!IsWindowVisible(GetDlgItem(notch,3180))&&windowText(GetDlgItem(notch,3140))==L"All","an empty list");checkFit(notch,"empty");snapshot(notch,L"home-empty");
    repository.insert(NewTask(L"Send the revised drawings for the second floor and the garden to the contractor",currentTime()+86400,-1,true));
    repository.insert(NewTask(L"\u0627\u062C\u062A\u0645\u0627\u0639 \u0645\u0639 \u0627\u0644\u0645\u0642\u0627\u0648\u0644 \u0644\u0645\u0631\u0627\u062C\u0639\u0629 \u0627\u0644\u0631\u0633\u0648\u0645\u0627\u062A",currentTime()+2*86400,-1,false));
    repository.insert(NewTask(L"Pick up coffee beans"));
    click(notch,3141);click(notch,3140);pump(application,200);checkFit(notch,"long titles");snapshot(notch,L"home-long-titles");
    click(notch,3039);pump(application,320);SetDlgItemTextW(notch,3030,L"exit perch");expect(best(notch)&&windowText(best(notch))==L"Exit Perch","Exit is one search away");
    PostMessageW(notch,WM_COMMAND,MAKEWPARAM(GetDlgCtrlID(best(notch)),BN_CLICKED),0);
    for(MSG message{};IsWindow(window)&&GetMessageW(&message,nullptr,0,0)>0;)DispatchMessageW(&message);
    expect(!IsWindow(window)&&!find(L"Perch.Notch"),"the Exit button releases everything");
}
}
int main() {
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_LISTVIEW_CLASSES|ICC_STANDARD_CLASSES|ICC_DATE_CLASSES};InitCommonControlsEx(&controls);
    Gdiplus::GdiplusStartupInput input;ULONG_PTR token=0;Gdiplus::GdiplusStartup(&token,&input,nullptr);
    wchar_t temporary[MAX_PATH]{};GetTempPathW(MAX_PATH,temporary);
    auto directory=std::wstring(temporary)+L"Perch.AppTests."+number(GetCurrentProcessId());
    int result=0;
    try {ensureDirectory(directory);startupEntry();app(directory);std::cout<<"PASS: "<<checks<<" app, notch, card and tray checks.\n";}
    catch(const std::exception& error){std::cerr<<"FAIL after "<<checks<<": "<<error.what()<<'\n';result=1;}
    for(auto name:{L"prayer.ini",L"settings.ini",L"tasks.db",L"tasks.db-journal",L"tasks.db-wal",L"tasks.db-shm"})DeleteFileW((directory+L"\\"+name).c_str());
    RemoveDirectoryW(directory.c_str());
    Gdiplus::GdiplusShutdown(token);return result;
}
