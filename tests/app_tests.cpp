// Runs the real main window, notch and cards with disposable data. No network, clock or Run-key changes.
#include "../src/platform/app_settings.h"
#include "../src/platform/prayer_location.h"
#include "../src/platform/task_time.h"
#include "../src/platform/tray.h"
#include "../src/infrastructure/sqlite_repository.h"
#include "../src/presentation/window.h"
#include "../src/presentation/motion.h"
#include "../src/presentation/theme.h"
#include <gdiplus.h>
#include <functional>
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
        while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE))if(!app.translate(message)){TranslateMessage(&message);DispatchMessageW(&message);}
        Sleep(5);
    }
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
// The workspace stays closed here: everything must work from the notch alone.
void features(MainWindow& application,SqliteRepository& repository,HWND window,HWND notch,const std::wstring& directory) {
    auto open=[&]{click(notch,3002);pump(application,320);click(notch,3026);pump(application,320);};
    auto key=[&](HWND target,WPARAM code){PostMessageW(target,WM_KEYDOWN,code,0);pump(application,60);};
    open();HWND finder=GetDlgItem(notch,3030);
    expect(IsWindowVisible(finder)!=FALSE,"one click reaches all features");checkFit(notch,"features");
    for(int i=0;i<12;++i)expect(IsWindowVisible(GetDlgItem(notch,3100+i))&&!windowText(GetDlgItem(notch,3100+i)).empty(),"every tile is shown and named");
    const wchar_t* names[]={L"Today & overdue",L"Focus session",L"Stopwatch",L"Calendar",L"Prayer times",L"Power schedule",L"Google Calendar",L"Open workspace",L"Theme",
        L"Back up tasks",L"Settings & data",L"About & shortcuts",L"Add a task",L"All tasks",L"Upcoming tasks",L"Important tasks",L"Completed tasks",L"Undo last change",L"Import tasks",
        L"Export to a spreadsheet",L"Open data folder",L"Dark theme",L"Light theme",L"Match Windows theme",L"Quick capture shortcut",L"Next prayer in the notch",L"Start with Windows",L"Hide the notch",L"Exit Perch"};
    for(auto name:names) {
        SetWindowTextW(finder,name);
        auto message="first result for \""+toUtf8(name)+"\" is \""+toUtf8(windowText(GetDlgItem(notch,3120)))+"\"";
        expect(IsWindowVisible(GetDlgItem(notch,3120))&&windowText(GetDlgItem(notch,3120)).find(name)==0,message.c_str());
    }
    SetWindowTextW(finder,L"t");pump(application,50);checkFit(notch,"results");
    SetWindowTextW(finder,L"nothing has this name");expect(!IsWindowVisible(GetDlgItem(notch,3120)),"no result");
    SetFocus(finder);key(finder,VK_ESCAPE);expect(windowText(finder).empty()&&IsWindowVisible(GetDlgItem(notch,3100)),"Escape clears the search");
    key(finder,VK_DOWN);expect(GetFocus()==GetDlgItem(notch,3100),"arrow keys enter the tiles");
    key(GetFocus(),VK_RIGHT);key(GetFocus(),VK_DOWN);expect(GetFocus()==GetDlgItem(notch,3105),"and move as a grid");
    key(GetFocus(),VK_ESCAPE);expect(IsWindowVisible(GetDlgItem(notch,3006))&&!IsWindowVisible(finder),"Escape returns to the tasks");
    click(notch,3003);pump(application,320);

    const std::pair<const wchar_t*,const wchar_t*> tools[]={{L"Stopwatch",L"Perch.Stopwatch"},{L"Calendar",L"Perch.LocalCalendar"},{L"Prayer times",L"Perch.PrayerTimes"},
        {L"Power schedule",L"Perch.PowerSchedule"},{L"Google Calendar",L"Perch.Calendar"}};
    for(auto& tool:tools) {
        open();SetWindowTextW(finder,tool.first);SetFocus(finder);key(finder,VK_RETURN);pump(application,320);
        HWND opened=find(tool.second);
        expect(opened!=nullptr,"a tool opens while the workspace is closed");
        expect(!IsWindowVisible(window)&&!IsWindowVisible(finder),"the workspace stays closed and the notch collapses");
        SendMessageW(opened,WM_CLOSE,0,0);pump(application,30);expect(!find(tool.second),"the tool closes");
    }
    open();SetWindowTextW(finder,L"dark theme");click(notch,3120);pump(application,50);
    expect(AppSettings(directory).appearance==2&&IsWindowVisible(finder)&&windowText(GetDlgItem(notch,3120))==L"Dark theme, Current","a setting changes in place");
    SetWindowTextW(finder,L"match windows");click(notch,3120);pump(application,50);expect(AppSettings(directory).appearance==0,"and changes back");

    auto wanted=repository.insert(L"Quarterly zebra report");
    SetWindowTextW(finder,L"zebra");expect(windowText(GetDlgItem(notch,3120))==L"Open task: Quarterly zebra report","tasks are found too");
    click(notch,3120);pump(application,320);expect(IsWindowVisible(window)!=FALSE,"a found task opens in the workspace");SendMessageW(window,WM_CLOSE,0,0);

    open();SetWindowTextW(finder,L"completed tasks");click(notch,3120);pump(application,320);
    int done=repository.counts().completed;
    expect(done>0&&windowText(GetDlgItem(notch,3027)).find(L"Completed")!=std::wstring::npos,"lists open in the notch");checkFit(notch,"completed list");
    expect(windowText(GetDlgItem(notch,3050)).find(L"Reopen ")==0,"completed tasks can be reopened");
    click(notch,3050);pump(application,700);expect(repository.counts().completed==done-1,"reopened");
    click(notch,3003);pump(application,320);

    for(int i=0;i<4;++i)repository.insert(NewTask(L"Filler "+number(i)));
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
    click(notch,3003);pump(application,320);
    repository.remove(wanted.id);
    while(HWND card=find(L"Perch.Card"))click(card,2100);
}
void app(const std::wstring& directory) {
    auto matches=prayer::findCities(L"Cairo");expect(!matches.empty(),"test city exists");
    prayer::Preference preference;preference.city=matches.front();
    // Keep any due prayer acknowledged: these tests must not play audio.
    prayer::savePreference(directory+L"\\prayer.ini",preference);
    for(int i=0;i<prayer::Count;++i)prayer::savePrayerDelivery(directory+L"\\prayer.ini",i,currentTime()+3*86400);
    SqliteRepository repository(directory+L"\\tasks.db");
    auto first=repository.insert(NewTask(L"Send the revised drawings",currentTime()+7200,-1,true));
    repository.insert(NewTask(L"Pick up coffee beans"));repository.insert(NewTask(L"Book a train to Alexandria"));repository.insert(NewTask(L"Call the bank"));
    MainWindow application(repository,directory,std::unique_ptr<CalendarGateway>(new OfflineGateway));
    HWND window=application.create(GetModuleHandleW(nullptr),SW_HIDE);
    expect(IsWindow(window)&&!IsWindowVisible(window),"background start keeps the workspace hidden");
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

    SendMessageW(window,restorePerchMessage,0,0);expect(IsWindowVisible(window),"tray or shortcut restores the workspace");
    HWND list=GetDlgItem(window,203);
    auto select=[&](int row){ListView_SetItemState(list,row,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);};
    // Plain, with the date row open, then also with a task selected.
    for(int state=0;state<3;++state)for(auto& size:{SIZE{1400,900},SIZE{1100,790},SIZE{900,700},SIZE{700,600},SIZE{440,400}}) {
        if(size.cx==1400&&state==1)click(window,310);
        if(size.cx==1400&&state==2)select(1);
        SetWindowPos(window,nullptr,0,0,size.cx,size.cy,SWP_NOZORDER|SWP_NOACTIVATE);pump(application,30);
        RECT client{};GetClientRect(window,&client);std::vector<RECT> placed;
        for(HWND child=GetWindow(window,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)) {
            if(!IsWindowVisible(child))continue;
            RECT r{};GetWindowRect(child,&r);MapWindowPoints(nullptr,window,reinterpret_cast<POINT*>(&r),2);
            if(r.left<0||r.right>client.right)throw std::runtime_error("workspace control overflows: "+std::to_string(GetDlgCtrlID(child)));
            for(auto& other:placed){RECT overlap{};if(IntersectRect(&overlap,&r,&other))throw std::runtime_error("workspace controls overlap at width "+std::to_string(size.cx)+": id "+std::to_string(GetDlgCtrlID(child))+" at y "+std::to_string(r.top)+"-"+std::to_string(r.bottom)+" x "+std::to_string(r.left)+" over y "+std::to_string(other.top)+"-"+std::to_string(other.bottom)+" x "+std::to_string(other.left));}
            placed.push_back(r);++checks;
        }
    }
    expect(IsWindowVisible(GetDlgItem(window,208))&&windowText(GetDlgItem(window,310))!=L"Schedule","Schedule opens the date row with a suggested time");
    SetDlgItemTextW(window,202,L"Scheduled here");click(window,105);
    auto scheduled=repository.page(Query{Filter::All,L"Scheduled here"},0,1).front();
    expect(scheduled.dueAt>currentTime()&&!IsWindowVisible(GetDlgItem(window,208)),"a scheduled task is saved and the row closes again");
    click(window,310);click(window,310);SetDlgItemTextW(window,202,L"No date");click(window,105);
    expect(repository.page(Query{Filter::All,L"No date"},0,1).front().dueAt==0,"closing the row removes the time");
    repository.remove(scheduled.id);repository.remove(repository.page(Query{Filter::All,L"No date"},0,1).front().id);

    // Row buttons are clicked by position: check, title, edit, delete, star.
    SetWindowPos(window,nullptr,0,0,1100,600,SWP_NOZORDER|SWP_NOACTIVATE);SendMessageW(window,WM_TIMER,1,0);
    auto rowClick=[&](int row,int fromRight) {
        RECT r{};GetClientRect(list,&r);HDC dc=GetDC(list);int dpi=GetDeviceCaps(dc,LOGPIXELSX);ReleaseDC(list,dc);
        NMITEMACTIVATE hit{};hit.hdr={list,203,static_cast<UINT>(NM_CLICK)};hit.iItem=row;
        hit.ptAction={fromRight?r.right-MulDiv(fromRight,dpi,96):MulDiv(28,dpi,96),0};SendMessageW(window,WM_NOTIFY,203,reinterpret_cast<LPARAM>(&hit));
    };
    auto rows=repository.page(Query{},0,10);int row=0,all=repository.counts().all;
    while(rows.at(row).starred)++row;
    TaskId target=rows[row].id;
    rowClick(row,26);expect(repository.get(target).starred,"the star marks a task important");click(window,107);
    rowClick(row,0);expect(repository.get(target).completed,"the circle completes a task");click(window,107);
    rowClick(row,62);expect(repository.counts().all==all-1,"the bin deletes a task");click(window,107);expect(repository.counts().all==all,"and Undo brings it back");
    rowClick(row,98);expect(windowText(GetDlgItem(window,202))==rows[row].title,"the pencil edits a task");click(window,106);

    // Selection and the first visible row stay exact while the picture eases.
    for(int i=0;i<40;++i)repository.insert(L"Scroll "+number(i));
    click(window,101);SendMessageW(GetDlgItem(window,101),CB_SETCURSEL,0,0);SendMessageW(window,WM_COMMAND,MAKEWPARAM(101,CBN_SELENDOK),0);
    SendMessageW(list,WM_MOUSEWHEEL,MAKEWPARAM(0,-WHEEL_DELTA*3),0);int top=ListView_GetTopIndex(list);
    expect(top>0,"the wheel scrolls the list at once");pump(application,350);expect(ListView_GetTopIndex(list)==top,"easing does not move the list");
    SendMessageW(list,WM_KEYDOWN,VK_END,0);expect(ListView_GetNextItem(list,-1,LVNI_SELECTED)==ListView_GetItemCount(list)-1,"End selects the last task");
    for(auto& task:repository.page(Query{Filter::All,L"Scroll"},0,60))repository.remove(task.id);
    SetDlgItemTextW(window,201,L"");SendMessageW(window,WM_TIMER,1,0);pump(application,300);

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
    SetWindowPos(window,nullptr,40,30,1000,700,SWP_NOZORDER|SWP_NOACTIVATE);
    SetDlgItemTextW(window,202,L"Unsaved words");
    SendMessageW(GetDlgItem(window,101),CB_SETCURSEL,2,0);SendMessageW(window,WM_COMMAND,MAKEWPARAM(101,CBN_SELENDOK),0);
    expect(windowText(GetDlgItem(window,202))==L"Unsaved words","changing lists keeps the draft");
    SetDlgItemTextW(window,202,L"");

    SendMessageW(window,WM_CLOSE,0,0);
    expect(IsWindow(window)&&!IsWindowVisible(window)&&find(L"Perch.Notch"),"closing keeps the app and notch running");
    {AppSettings saved(directory);expect(saved.windowPlace.left==40&&saved.windowPlace.right==1040&&!saved.windowMaximized,"the window place is remembered");}
    expect(find(L"Perch.Card")!=nullptr,"first close explains that");click(find(L"Perch.Card"),2100);
    auto task=repository.insert(L"Background reminder",currentTime()-10,0);
    auto other=repository.insert(L"Second reminder",currentTime()-10,0);
    SendMessageW(window,WM_TIMER,2,0);
    HWND card=find(L"Perch.Card");expect(card!=nullptr,"task reminders work while the workspace is closed");
    expect(!repository.get(task.id).reminderDeliveredAt,"unanswered reminders survive an exit");
    expect(GetForegroundWindow()!=card,"cards do not take focus");
    int shown=0;for(HWND w=GetTopWindow(nullptr);w;w=GetWindow(w,GW_HWNDNEXT)){wchar_t name[40]{};GetClassNameW(w,name,40);if(GetWindowThreadProcessId(w,nullptr)==GetCurrentThreadId()&&IsWindowVisible(w)&&std::wstring(name)==L"Perch.Card")++shown;}
    expect(shown==2,"one reminder never blocks another");
    for(int i=0;i<2;++i){card=find(L"Perch.Card");click(card,windowText(card).find(L"Background")!=std::wstring::npos?2101:2100);}
    expect(repository.get(task.id).snoozeUntil>currentTime()&&repository.get(other.id).completed,"snooze and done");
    expect(!find(L"Perch.Card"),"answered cards close");
    features(application,repository,window,find(L"Perch.Notch"),directory);
    SendMessageW(window,RegisterWindowMessageW(L"TaskbarCreated"),0,0);
    SendMessageW(window,restorePerchMessage,0,0);expect(IsWindowVisible(window),"window reopens after Explorer restarts");
    SendMessageW(window,WM_COMMAND,exitPerchCommand,0);
    expect(!IsWindow(window)&&!find(L"Perch.Notch"),"exit releases everything");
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
