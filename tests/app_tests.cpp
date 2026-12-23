// Runs the real notch, its tools and cards with disposable data. No network, clock or Run-key changes.
#include "../src/platform/app_settings.h"
#include "../src/platform/prayer_location.h"
#include "../src/platform/task_time.h"
#include "../src/platform/tray.h"
#include "../src/infrastructure/sqlite_repository.h"
#include "../src/presentation/window.h"
#include "../src/presentation/motion.h"
#include "../src/presentation/tool_panel.h"
#include "../src/presentation/theme.h"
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
void checkFit(HWND content,const char* name) {
    RECT client{};GetClientRect(content,&client);std::vector<RECT> placed;
    for(HWND child=GetWindow(content,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)) {
        if(!IsWindowVisible(child))continue;
        RECT r{};GetWindowRect(child,&r);MapWindowPoints(nullptr,content,reinterpret_cast<POINT*>(&r),2);
        if(r.left<0||r.top<0||r.right>client.right||r.bottom>client.bottom)throw std::runtime_error(std::string(name)+": a control is cut off");
        for(auto& other:placed){RECT overlap{};if(IntersectRect(&overlap,&r,&other)&&GetDlgCtrlID(child)!=3007)throw std::runtime_error(std::string(name)+": controls overlap, id "+std::to_string(GetDlgCtrlID(child)));}
        if(GetDlgCtrlID(child)!=3007)placed.push_back(r);
        ++checks;
    }
}
// The search result that Enter opens.
HWND best(HWND notch) {
    HWND found=GetDlgItem(notch,LOWORD(SendMessageW(notch,DM_GETDEFID,0,0)));return found&&IsWindowVisible(found)?found:nullptr;
}
// The categories: every tile is in one place, and the keyboard reaches all of them.
void categories(MainWindow& application,HWND notch) {
    auto key=[&](HWND target,WPARAM code){PostMessageW(target,WM_KEYDOWN,code,0);pump(application,60);};
    click(notch,3002);pump(application,320);click(notch,3026);pump(application,320);
    const int tiles[]={5,6,4,5,6,5};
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
// Every feature, opened the way a person would.
void features(MainWindow& application,SqliteRepository& repository,HWND window,HWND notch,const std::wstring& directory) {
    auto open=[&]{click(notch,3002);pump(application,320);click(notch,3039);pump(application,320);};
    auto key=[&](HWND target,WPARAM code){PostMessageW(target,WM_KEYDOWN,code,0);pump(application,60);};
    open();HWND finder=GetDlgItem(notch,3030);
    expect(IsWindowVisible(finder)!=FALSE,"the search opens");checkFit(notch,"search");
    const wchar_t* names[]={L"Today & overdue",L"Focus session",L"Stopwatch",L"File shelf",L"Calendar",L"Prayer times",L"Power schedule",L"New task",L"Theme",
        L"Back up tasks",L"Settings & data",L"About & shortcuts",L"Quick capture",L"All tasks",L"Upcoming tasks",L"Important tasks",L"Completed tasks",L"Undo last change",L"Import tasks",
        L"Export to a spreadsheet",L"Open data folder",L"Dark theme",L"Light theme",L"Match Windows theme",L"Quick capture shortcut",L"Prayer time reminders",L"Next prayer in the notch",L"What's playing in the notch",L"Notch follows your screen",L"Start with Windows",L"Hide the notch",L"Exit Perch"};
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

    const std::pair<const wchar_t*,const wchar_t*> tools[]={{L"Stopwatch",L"Perch.Stopwatch"},{L"Calendar",L"Perch.LocalCalendar"},{L"Prayer times",L"Perch.PrayerTimes"},
        {L"Power schedule",L"Perch.PowerSchedule"},{L"File shelf",L"Perch.Shelf"}};
    for(auto& tool:tools) {
        open();SetWindowTextW(finder,tool.first);SetFocus(finder);key(finder,VK_RETURN);pump(application,320);
        HWND opened=panel(notch,tool.second);
        expect(opened!=nullptr,"a tool opens inside the notch");
        expect(!IsWindowVisible(finder)&&IsWindowVisible(GetDlgItem(notch,3031)),"with a way back");checkFit(notch,"tool");
        expect(opened==GetFocus()||IsChild(opened,GetFocus()),"and the keyboard goes to it");
        if(std::wstring(tool.second)==L"Perch.Shelf") {
            HWND share=nullptr;
            EnumChildWindows(opened,[](HWND c,LPARAM l)->BOOL{if(GetDlgCtrlID(c)==1007){*reinterpret_cast<HWND*>(l)=c;return FALSE;}return TRUE;},reinterpret_cast<LPARAM>(&share));
            expect(share&&windowText(share)==L"Share"&&!IsWindowEnabled(share),"the shelf can share chosen files, once some are chosen");
        }
        RECT inside{};GetClientRect(opened,&inside);SCROLLINFO bar{};bar.cbSize=sizeof(bar);bar.fMask=SIF_RANGE|SIF_PAGE;GetScrollInfo(opened,SB_VERT,&bar);
        int available=ui::monitorWorkArea(notch).bottom-ui::monitorWorkArea(notch).top;RECT outer{};GetWindowRect(notch,&outer);
        expect(static_cast<int>(bar.nPage)>bar.nMax||outer.bottom-outer.top>=available*8/10,"the notch fits around the whole tool");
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
    expect(done>0&&windowText(GetDlgItem(notch,3027)).find(L"Completed")!=std::wstring::npos,"lists open in the notch");checkFit(notch,"completed list");
    expect(windowText(GetDlgItem(notch,3050)).find(L"Reopen ")==0,"completed tasks can be reopened");
    click(notch,3050);pump(application,700);expect(repository.counts().completed==done-1,"reopened");
    click(notch,3003);pump(application,320);

    std::vector<TaskId> fillers;for(int i=0;i<10;++i)fillers.push_back(repository.insert(NewTask(L"Filler "+number(i))).id);
    click(notch,3002);pump(application,320);auto top=windowText(GetDlgItem(notch,3060));
    expect(!IsWindowEnabled(GetDlgItem(notch,3028))&&IsWindowEnabled(GetDlgItem(notch,3029)),"longer lists have pages");checkFit(notch,"pages");
    click(notch,3029);pump(application,320);expect(windowText(GetDlgItem(notch,3060))!=top,"next tasks");
    for(int i=0;i<40;++i)click(notch,3029);
    expect(!IsWindowEnabled(GetDlgItem(notch,3029))&&IsWindowVisible(GetDlgItem(notch,3060)),"the last page has tasks");
    SendMessageW(notch,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),0);pump(application,50);expect(IsWindowEnabled(GetDlgItem(notch,3029))!=FALSE,"the wheel turns pages");
    for(int i=0;i<40;++i)click(notch,3028);
    expect(windowText(GetDlgItem(notch,3060))==top,"back to the first page");
    int before=repository.counts().all;SetFocus(GetDlgItem(notch,3060));key(GetFocus(),VK_DELETE);
    expect(repository.counts().all==before-1,"Delete removes a task");click(notch,3009);pump(application,50);expect(repository.counts().all==before,"Undo restores it");
    HWND more=GetDlgItem(notch,3008);expect(windowText(more)==L"Show more"&&!IsWindowVisible(GetDlgItem(notch,3063)),"three tasks at first");
    click(notch,3008);pump(application,320);expect(IsWindowVisible(GetDlgItem(notch,3067))&&windowText(more)==L"Show less"&&AppSettings(directory).longList,"eight on request, remembered");checkFit(notch,"long list");
    SetFocus(GetDlgItem(notch,3060));key(GetFocus(),VK_DOWN);expect(GetFocus()==GetDlgItem(notch,3061),"arrows move between tasks");
    key(GetFocus(),VK_F2);pump(application,320);expect(panel(notch,L"Perch.TaskEditor")!=nullptr,"F2 edits");key(GetFocus(),VK_ESCAPE);pump(application,320);
    click(notch,3008);pump(application,320);expect(!IsWindowVisible(GetDlgItem(notch,3063)),"and back to three");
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
    SetDlgItemTextW(editor,901,L"Renew the licence");expect(!IsWindowVisible(GetDlgItem(editor,902)),"no date unless wanted");
    click(editor,915);pump(application,320);expect(IsWindowVisible(GetDlgItem(editor,902))&&IsWindowVisible(GetDlgItem(editor,905)),"a day opens date, time, reminder and repeat");checkFit(editor,"scheduled task");
    SendDlgItemMessageW(editor,904,CB_SETCURSEL,2,0);SendDlgItemMessageW(editor,905,CB_SETCURSEL,RepeatWeekly,0);click(editor,906);
    click(editor,908);pump(application,320);HWND calendar=panel(notch,L"Perch.LocalCalendar");
    expect(calendar&&!panel(notch,L"Perch.TaskEditor"),"the calendar opens for the date");
    key(GetFocus(),VK_ESCAPE);pump(application,320);expect(panel(notch,L"Perch.TaskEditor")&&windowText(GetDlgItem(editor,901))==L"Renew the licence","and returns with nothing lost");
    click(editor,908);pump(application,320);
    for(HWND child=GetWindow(calendar,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT))if(windowText(child)==L"Use for task"){click(calendar,GetDlgCtrlID(child));break;}
    pump(application,320);expect(panel(notch,L"Perch.TaskEditor")!=nullptr,"a chosen time returns to the task");
    click(editor,909);pump(application,320);
    auto saved=repository.page(Query{Filter::All,L"Renew the licence"},0,1).at(0);auto day=localTaskTime(saved.dueAt);
    expect(saved.starred&&saved.repeat==RepeatWeekly&&saved.reminderMinutes>0&&day.wHour==9&&saved.dueAt>currentTime(),"every detail is saved");
    expect(IsWindowVisible(entry)&&!panel(notch,L"Perch.TaskEditor"),"saving returns to the list");

    int row=0;while(row<3&&windowText(GetDlgItem(notch,3060+row)).find(L"Renew the licence")==std::wstring::npos)++row;expect(row<3,"it is listed");
    click(notch,3060+row);pump(application,320);expect(windowText(editor)==L"Edit task"&&windowText(GetDlgItem(editor,911))==L"Complete","a task opens with its details");checkFit(editor,"edit task");
    SetDlgItemTextW(editor,901,L"Renew the driving licence");SetFocus(GetDlgItem(editor,901));
    key(GetFocus(),VK_ESCAPE);expect(panel(notch,L"Perch.TaskEditor")!=nullptr,"the first Escape protects unsaved changes");
    click(notch,3003);pump(application,320);expect(!panel(notch,L"Perch.TaskEditor"),"the notch may close meanwhile");
    click(notch,3001);pump(application,320);expect(panel(notch,L"Perch.TaskEditor")&&windowText(GetDlgItem(editor,901))==L"Renew the driving licence","and opens where the work was left");
    click(editor,907);click(editor,906);click(editor,909);pump(application,320);
    auto changed=repository.get(saved.id);expect(changed.title==L"Renew the driving licence"&&!changed.dueAt&&!changed.starred&&changed.repeat==RepeatNone,"every change is saved together");
    click(notch,3009);pump(application,50);auto back=repository.get(saved.id);
    expect(back.title==saved.title&&back.dueAt==saved.dueAt&&back.starred&&back.repeat==RepeatWeekly&&back.reminderMinutes==saved.reminderMinutes,"and one Undo restores them all");

    SetWindowTextW(entry,L"Meeting tomorrow at 3pm #important");SendMessageW(notch,WM_TIMER,4,0);pump(application,320);click(notch,3033);pump(application,320);
    expect(panel(notch,L"Perch.TaskEditor")&&windowText(GetDlgItem(editor,901))==L"Meeting"&&IsWindowVisible(GetDlgItem(editor,902))&&windowText(entry).empty(),"typed details move to the editor");
    SendMessageW(window,restorePerchMessage,0,0);pump(application,320);expect(panel(notch,L"Perch.TaskEditor")!=nullptr,"the tray returns to unsaved work");
    click(editor,910);pump(application,320);expect(!panel(notch,L"Perch.TaskEditor"),"Cancel discards it");

    auto openSaved=[&]{for(int i=0;i<3;++i)if(windowText(GetDlgItem(notch,3060+i)).find(L"Renew the licence")!=std::wstring::npos){click(notch,3060+i);break;}pump(application,320);expect(panel(notch,L"Perch.TaskEditor")!=nullptr,"open the saved task");};
    openSaved();click(editor,912);pump(application,320);expect(IsWindowVisible(GetDlgItem(notch,3023))!=FALSE,"focus starts from a task");key(GetFocus(),VK_ESCAPE);pump(application,320);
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
    expect(IsWindowVisible(GetDlgItem(notch,3062))!=FALSE,"three rows");checkFit(notch,"tasks");
    HWND entry=GetDlgItem(notch,3006);
    SetWindowTextW(entry,L"Plain errand");click(notch,3007);pump(application,320);
    expect(repository.counts().active==5&&windowText(entry).empty(),"plain text is saved literally and the entry clears");
    expect(IsWindowEnabled(GetDlgItem(notch,3009))!=FALSE,"undo is offered");
    click(notch,3009);pump(application,50);expect(repository.counts().active==4,"undo removes the captured task");

    SetWindowTextW(entry,L"Meeting tomorrow at 3pm #important");SendMessageW(notch,WM_TIMER,4,0);pump(application,320);
    expect(IsWindowVisible(GetDlgItem(notch,3010))&&IsWindowVisible(GetDlgItem(notch,3011))&&IsWindowVisible(GetDlgItem(notch,3012)),"time, importance and reminder chips");
    checkFit(notch,"capture");
    click(notch,3012);click(notch,3017);pump(application,320);
    auto meeting=repository.page(Query{},0,1).front();
    expect(meeting.title==L"Meeting"&&meeting.starred&&meeting.reminderMinutes==0&&localTaskTime(meeting.dueAt).wHour==15,"reviewed capture is saved in one step");
    SetWindowTextW(entry,L"Meeting tomorrow at 3pm #important");click(notch,3017);pump(application,320);
    expect(IsWindowVisible(GetDlgItem(notch,3018))&&repository.counts().active==5,"a duplicate asks first");checkFit(notch,"duplicate");
    click(notch,3019);pump(application,320);expect(repository.counts().active==6,"add anyway");
    SetWindowTextW(entry,L"Lunch tomorrow");SendMessageW(notch,WM_TIMER,4,0);pump(application,320);checkFit(notch,"missing time");
    click(notch,3017);expect(repository.counts().active==6&&windowText(entry)==L"Lunch tomorrow","a missing time blocks saving and keeps the text");
    click(notch,3013);pump(application,50);expect(windowText(entry)==L"Lunch tomorrow 9:00","a suggestion completes the time");
    click(notch,3016);pump(application,320);expect(repository.findDuplicate(L"Lunch tomorrow 9:00",0)!=0,"keep original text saves every word");

    SetWindowTextW(entry,L"Draft that stays");pump(application,20);click(notch,3003);pump(application,320);
    expect(!IsWindowVisible(entry)&&windowText(entry)==L"Draft that stays","collapsing keeps the draft");
    SetWindowTextW(entry,L"");

    click(notch,3002);pump(application,320);click(notch,3005);pump(application,320);
    expect(IsWindowVisible(GetDlgItem(notch,3023))!=FALSE,"focus durations");
    HWND fieldLabel=GetWindow(GetDlgItem(notch,3023),GW_HWNDPREV);
    expect(windowText(fieldLabel)==L"Focus minutes"&&IsWindowVisible(fieldLabel),"duration fields are labelled");checkFit(notch,"focus setup");
    SetDlgItemTextW(notch,3023,L"0");click(notch,3020);pump(application,50);
    expect(IsWindowVisible(GetDlgItem(notch,3023))!=FALSE,"invalid minutes are refused");
    SetDlgItemTextW(notch,3023,L"30");click(notch,3020);pump(application,320);
    expect(windowText(GetDlgItem(notch,3020))==L"Pause","focus starts");checkFit(notch,"focus");
    click(notch,3020);expect(windowText(GetDlgItem(notch,3020))==L"Resume","pause");
    click(notch,3003);pump(application,320);expect(windowText(GetDlgItem(notch,3001))==L"Paused, open","collapsed notch shows the session");
    click(notch,3001);pump(application,320);click(notch,3022);pump(application,320);
    expect(AppSettings(directory).focus.focus==30,"durations are remembered");
    click(notch,3050);pump(application,700);expect(repository.get(first.id).completed||repository.counts().completed==1,"a circle completes its task");
    click(notch,3003);pump(application,320);

    SendMessageW(window,restorePerchMessage,0,0);pump(application,320);
    expect(!IsWindowVisible(window)&&IsWindowVisible(entry),"the tray or shortcut opens the notch");click(notch,3003);pump(application,320);
    editing(application,repository,window,notch);

    // Appearance
    ui::appearance()=2;ui::Palette dark;dark.update();ui::appearance()=1;ui::Palette light;light.update();
    expect(light.highContrast||(dark.dark&&!light.dark&&GetRValue(dark.text)>GetRValue(dark.canvas)&&GetRValue(light.text)<GetRValue(light.canvas)),"both themes keep text readable");
    ui::appearance()=0;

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
    features(application,repository,window,find(L"Perch.Notch"),directory);
    SendMessageW(window,RegisterWindowMessageW(L"TaskbarCreated"),0,0);
    // Hidden on purpose: still one click on the tray icon away.
    click(notch,3002);pump(application,320);click(notch,3039);pump(application,320);SetDlgItemTextW(notch,3030,L"hide the notch");click(notch,GetDlgCtrlID(best(notch)));pump(application,320);
    expect(!find(L"Perch.Notch")&&!AppSettings(directory).notch,"the notch can be hidden");
    SendMessageW(window,restorePerchMessage,0,0);pump(application,320);notch=find(L"Perch.Notch");expect(notch&&IsWindowVisible(GetDlgItem(notch,3006)),"the tray still opens everything");
    checkFit(notch,"exit button");
    // A running focus session must be confirmed before the Exit button ends anything.
    click(notch,3005);pump(application,320);click(notch,3020);pump(application,320);
    expect(IsWindowVisible(GetDlgItem(notch,3034))!=FALSE,"the focus view has an Exit button");checkFit(notch,"focus exit");
    static bool asked;asked=false;
    SetTimer(nullptr,0,200,[](HWND,UINT,UINT_PTR id,DWORD){
        if(HWND dialog=find(L"#32770")){asked=true;KillTimer(nullptr,id);EndDialog(dialog,IDCANCEL);}
    });
    click(notch,3034);pump(application,700);
    expect(asked&&IsWindow(window),"Exit asks first while focus runs, and Cancel keeps Perch open");
    click(notch,3022);pump(application,320);
    SendMessageW(window,restorePerchMessage,0,0);pump(application,320);
    notch=find(L"Perch.Notch");
    expect(IsWindowVisible(GetDlgItem(notch,3034))&&windowText(GetDlgItem(notch,3034))==L"Exit Perch","the task view has an Exit button");
    SendMessageW(notch,WM_COMMAND,MAKEWPARAM(3034,BN_CLICKED),0);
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
