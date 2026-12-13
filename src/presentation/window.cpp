#include "window.h"
#include "stopwatch_window.h"
#include "calendar_window.h"
#include "local_calendar_window.h"
#include "prayer_window.h"
#include "power_window.h"
#include "theme.h"
#include "responsive_layout.h"
#include "message_dialog.h"
#include "card_stack.h"
#include "notch_window.h"
#include "../infrastructure/sqlite_repository.h"
#include "../platform/app_settings.h"
#include "../platform/tray.h"
#include <commdlg.h>
#include <shlobj.h>
#include <cstdio>
#include <uxtheme.h>
#include "../platform/google_time.h"
#include <gdiplus.h>
#include <windowsx.h>
#include <algorithm>
#include <cmath>
#include <ctime>
#include <cwchar>
#include <utility>

#ifndef EM_SETCUEBANNER
#define EM_SETCUEBANNER 0x1501
#endif
#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif
#ifndef LVS_EX_DOUBLEBUFFER
#define LVS_EX_DOUBLEBUFFER 0x00010000
#endif

namespace dayapp {
namespace {
using namespace ui;
enum Control { TaskLists = 101, About = 104, Add, Cancel, Undo,
               Search = 201, Input, Tasks, Edit, Star, Remove, Complete, DueDate, DueTime, Reminder,
               PreviousPage = 301, NextPage, OpenStopwatch, OpenCalendar, OpenPower, OpenLocalCalendar, OpenPrayer, OpenSettings, RepeatRule };
enum Command { CompleteCommand = 401, StarCommand, EditCommand, DeleteCommand, FocusCommand };
enum SettingsCommand { ToggleNotch = 501, ToggleNotchPrayer, ToggleStartup, BackupCommand, ImportCommand, ExportCommand,
                       OpenDataFolder, QuickCapture, OpenWindow, ExitWindow, ShortcutBase = 520 };
const int captureHotkey = 1;
const UINT updateTaskListsMessage = WM_APP + 37;
const int reminderOffsets[] = {-1,0,5,15,30,60,1440};
const wchar_t* reminderNames[] = {L"No reminder",L"At task time",L"5 minutes before",L"15 minutes before",L"30 minutes before",L"1 hour before",L"1 day before"};
const wchar_t* taskListNames[] = {L"All tasks", L"Today & overdue", L"Upcoming", L"Important", L"Completed"};
const Filter taskListFilters[] = {Filter::All, Filter::Today, Filter::Upcoming, Filter::Important, Filter::Completed};
constexpr int taskListCount = 5;
std::wstring reminderDescription(const Task& task) {
    if (task.reminderMinutes < 0) return L"No reminder";
    std::wstring result = task.reminderMinutes == 0 ? L"Reminder at task time" :
        L"Reminder " + dayapp::number(task.reminderMinutes) + L" min before";
    if (task.reminderDeliveredAt) result += L" (delivered)";
    if (task.snoozeUntil) result += L" (snoozed)";
    return result;
}
std::wstring addedDate(const Task& task) {
    std::time_t timestamp = static_cast<std::time_t>(task.createdAt);
    std::tm* local = std::localtime(&timestamp);
    if (!local) return L"Saved on this device";
    wchar_t text[64]{}; std::wcsftime(text, 64, L"Added %b %d", local);
    return text;
}
}

struct MainWindow::Impl : NotchHost {
    SqliteRepository& repository;
    TaskService service;
    CalendarSyncService calendarSync;
    CalendarWindow calendarWindow;
    AppOptions options;
    GoogleClock googleClock;
    LocalCalendarWindow localCalendar;
    PrayerWindow prayers;
    TrayIcon tray;
    StartupEntry startup;
    AppSettings settings;
    CardStack cards;
    NotchWindow notch{*this};
    FocusTimer focusTimer;
    DuePreview duePreview;
    bool dueVisible=false,hotkeyRegistered=false,startHidden=false;
    Task nearestDue;
    std::uint64_t doneUntil=0;
    FocusDay focusToday;
    std::wstring focusDate,pendingCreditDate;
    int pendingCreditMinutes=0;
    const UINT taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");
    CalendarSyncRepository& calendarRepository;
    std::vector<std::wstring> calendarStatuses;
    StopwatchWindow stopwatch;
    PowerWindow powerWindow;
    HWND stopwatchButton = nullptr;
    HWND calendarButton = nullptr;
    HWND localCalendarButton = nullptr;
    HWND prayerButton = nullptr;
    HWND powerButton = nullptr, settingsButton = nullptr;
    std::wstring dataDirectory;
    HWND window = nullptr, input = nullptr, search = nullptr, list = nullptr;
    HWND taskListsLabel = nullptr, taskLists = nullptr, about = nullptr;
    HWND add = nullptr, cancel = nullptr, undo = nullptr, edit = nullptr, star = nullptr, remove = nullptr, complete = nullptr;
    HWND searchLabel = nullptr, inputLabel = nullptr, statusText = nullptr;
    HWND previousPage = nullptr, nextPage = nullptr, pageText = nullptr;
    HWND dueDateLabel = nullptr, dueDate = nullptr, dueTimeLabel = nullptr, dueTime = nullptr;
    HWND reminderLabel = nullptr, reminder = nullptr, reminderHint = nullptr;
    HWND repeatLabel = nullptr, repeat = nullptr;
    HFONT normal = nullptr, smallFont = nullptr, title = nullptr, bold = nullptr, brand = nullptr;
    HBRUSH surfaceBrush = nullptr, canvasBrush = nullptr, railBrush = nullptr;
    HIMAGELIST rowHeight = nullptr;
    Palette palette;
    Query query;
    Counts counts;
    int total = 0, offset = 0, dpi = 96, width = 1100, height = 740, rail = 218, mainX = 258;
    int listTop = 365, pageSize = 128;
    bool compact=false,stackedSearch=false,stackedSchedule=false,stackedActions=false;
    int rightEdge=0,headerY=35,searchY=57,composerY=165,dateY=230,reminderY=230,repeatY=230;
    int hintY=295,shortcutY=317,countY=339,dateWidth=190,timeX=0;
    std::vector<Task> cache;
    TaskId editingId = 0;
    bool refreshing = false, failed = false;
    HWND hovered = nullptr;
    std::wstring status = L"All changes saved on this device.";
    Impl(SqliteRepository& tasks, std::wstring directory, std::unique_ptr<CalendarGateway> gateway, AppOptions appOptions)
        : repository(tasks), service(tasks), calendarSync(tasks,std::move(gateway)), calendarWindow(calendarSync), options(appOptions),
          googleClock(appOptions.synchronizeClock), localCalendar(googleClock), prayers(googleClock,directory), settings(directory),
          calendarRepository(tasks), dataDirectory(std::move(directory)) { palette.update(); }
    ~Impl() {
        if (rowHeight) ImageList_Destroy(rowHeight);
        destroyFonts(); if (surfaceBrush) DeleteObject(surfaceBrush); if (canvasBrush) DeleteObject(canvasBrush); if (railBrush) DeleteObject(railBrush);
    }
    ui::ResponsiveLayout viewport;
    int px(int value) const { return MulDiv(value, dpi, 96); }
    RECT rect(int x, int y, int w, int h) const { return {px(x),px(y),px(x+w),px(y+h)}; }
    void destroyFonts() {
        for (HFONT font : {normal, smallFont, title, bold, brand}) if (font) DeleteObject(font);
        normal = smallFont = title = bold = brand = nullptr;
    }
    HFONT font(int size, int weight = FW_NORMAL) {
        return CreateFontW(-px(size),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    }
    void createFonts() {
        destroyFonts(); normal=font(15); smallFont=font(12); title=font(29,FW_SEMIBOLD); bold=font(14,FW_SEMIBOLD); brand=font(22,FW_SEMIBOLD);
        for (HWND control : {input, search, list, taskLists, about, stopwatchButton, calendarButton, localCalendarButton, prayerButton, powerButton, settingsButton, repeat, add, cancel, undo, edit, star, remove, complete, previousPage, nextPage, dueDate, dueTime, reminder})
            if (control) SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(normal), TRUE);
        for (HWND control : {searchLabel, inputLabel, statusText, pageText, dueDateLabel, dueTimeLabel, reminderLabel, repeatLabel, reminderHint}) if (control) SendMessageW(control,WM_SETFONT,reinterpret_cast<WPARAM>(smallFont),TRUE);
        for(HWND combo:{reminder,repeat})if(combo) { SendMessageW(combo,CB_SETITEMHEIGHT,static_cast<WPARAM>(-1),px(34)); SendMessageW(combo,CB_SETITEMHEIGHT,0,px(34)); }
        if(taskListsLabel) SendMessageW(taskListsLabel,WM_SETFONT,reinterpret_cast<WPARAM>(bold),TRUE);
        // Keep the native popup width tied to the field as the layout and DPI change.
        if(taskLists) { SendMessageW(taskLists,CB_SETITEMHEIGHT,static_cast<WPARAM>(-1),px(38)); SendMessageW(taskLists,CB_SETITEMHEIGHT,0,px(38)); }
        if (list) {
            HIMAGELIST next = ImageList_Create(1, px(88), ILC_COLOR32, 1, 0);
            ListView_SetImageList(list, next, LVSIL_SMALL);
            if (rowHeight) ImageList_Destroy(rowHeight);
            rowHeight = next;
        }
    }
    HWND button(const wchar_t* text, int id) {
        HWND control=CreateWindowExW(0,L"BUTTON",text,WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,
            0,0,0,0,window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),nullptr,nullptr);
        SetWindowSubclass(control,controlProcedure,1,reinterpret_cast<DWORD_PTR>(this));
        return control;
    }
    void controls() {
        taskListsLabel=CreateWindowExW(0,L"STATIC",L"To-do lists",WS_CHILD|WS_VISIBLE,0,0,0,0,window,nullptr,nullptr,nullptr);
        taskLists=CreateWindowExW(0,L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|CBS_DROPDOWNLIST|CBS_OWNERDRAWFIXED|CBS_HASSTRINGS|WS_VSCROLL,0,0,0,0,window,reinterpret_cast<HMENU>(TaskLists),nullptr,nullptr);
        for(const wchar_t* name:taskListNames) SendMessageW(taskLists,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name));
        SetWindowSubclass(taskLists,comboProcedure,1,reinterpret_cast<DWORD_PTR>(this));
        about=button(L"About & shortcuts",About);
        settingsButton=button(L"Settings & data",OpenSettings);
        stopwatchButton=button(L"Stopwatch",OpenStopwatch);
        localCalendarButton=button(L"Calendar",OpenLocalCalendar);
        prayerButton=button(L"Prayer times",OpenPrayer);
        prayers.attach(prayerButton);
        calendarButton=button(L"Google Calendar",OpenCalendar);
        powerButton=button(L"Power schedule",OpenPower);
        searchLabel=CreateWindowExW(0,L"STATIC",L"Search tasks",WS_CHILD|WS_VISIBLE,0,0,0,0,window,nullptr,nullptr,nullptr);
        search=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL,0,0,0,0,window,reinterpret_cast<HMENU>(Search),nullptr,nullptr);
        SendMessageW(search,EM_LIMITTEXT,240,0); SendMessageW(search,EM_SETCUEBANNER,TRUE,reinterpret_cast<LPARAM>(L"Find a task..."));
        inputLabel=CreateWindowExW(0,L"STATIC",L"Quick add",WS_CHILD|WS_VISIBLE,0,0,0,0,window,nullptr,nullptr,nullptr);
        input=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL,0,0,0,0,window,reinterpret_cast<HMENU>(Input),nullptr,nullptr);
        SendMessageW(input,EM_LIMITTEXT,240,0); SendMessageW(input,EM_SETCUEBANNER,TRUE,reinterpret_cast<LPARAM>(L"What would you like to get done?"));
        add=button(L"Add task",Add); cancel=button(L"Cancel",Cancel); undo=button(L"Undo",Undo);
        auto fieldLabel=[&](const wchar_t* text) { return CreateWindowExW(0,L"STATIC",text,WS_CHILD|WS_VISIBLE,0,0,0,0,window,nullptr,nullptr,nullptr); };
        dueDateLabel=fieldLabel(L"Task date (optional)");
        dueDate=CreateWindowExW(0,DATETIMEPICK_CLASSW,L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|DTS_SHOWNONE|DTS_SHORTDATEFORMAT,0,0,0,0,window,reinterpret_cast<HMENU>(DueDate),nullptr,nullptr);
        SYSTEMTIME range[2]{}; range[0].wYear=1971; range[0].wMonth=1; range[0].wDay=1;
        range[1].wYear=2999; range[1].wMonth=12; range[1].wDay=31;
        DateTime_SetRange(dueDate,GDTR_MIN|GDTR_MAX,range);
        SendMessageA(dueDate,DTM_SETFORMATA,0,reinterpret_cast<LPARAM>("yyyy-MM-dd"));
        dueTimeLabel=fieldLabel(L"Time");
        dueTime=CreateWindowExW(0,DATETIMEPICK_CLASSW,L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|DTS_TIMEFORMAT|DTS_UPDOWN,0,0,0,0,window,reinterpret_cast<HMENU>(DueTime),nullptr,nullptr);
        // Older MinGW headers misdefine DTM_SETFORMATW. The ANSI message also
        // works on Unicode controls and provides an exact 24-hour time.
        SendMessageA(dueTime,DTM_SETFORMATA,0,reinterpret_cast<LPARAM>("HH:mm:ss"));
        reminderLabel=fieldLabel(L"Reminder");
        reminder=CreateWindowExW(0,L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|CBS_DROPDOWNLIST|CBS_OWNERDRAWFIXED|CBS_HASSTRINGS|WS_VSCROLL,0,0,0,0,window,reinterpret_cast<HMENU>(Reminder),nullptr,nullptr);
        for (const wchar_t* name : reminderNames) SendMessageW(reminder,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name));
        SetWindowSubclass(reminder,comboProcedure,1,reinterpret_cast<DWORD_PTR>(this));
        repeatLabel=fieldLabel(L"Repeat");
        repeat=CreateWindowExW(0,L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|CBS_DROPDOWNLIST|CBS_OWNERDRAWFIXED|CBS_HASSTRINGS|WS_VSCROLL,0,0,0,0,window,reinterpret_cast<HMENU>(RepeatRule),nullptr,nullptr);
        for (int i=0;i<RepeatCount;++i) SendMessageW(repeat,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(repeatName(i)));
        SetWindowSubclass(repeat,comboProcedure,1,reinterpret_cast<DWORD_PTR>(this));
        resetSchedule();
        list=CreateWindowExW(0,WC_LISTVIEWW,L"Tasks",WS_CHILD|WS_VISIBLE|WS_TABSTOP|LVS_REPORT|LVS_OWNERDATA|LVS_NOCOLUMNHEADER|LVS_SINGLESEL|LVS_SHOWSELALWAYS,
            0,0,0,0,window,reinterpret_cast<HMENU>(Tasks),nullptr,nullptr);
        ListView_SetExtendedListViewStyle(list,LVS_EX_FULLROWSELECT);
        ListView_SetBkColor(list,palette.canvas); ListView_SetTextBkColor(list,palette.canvas); ListView_SetTextColor(list,palette.text);
        LVCOLUMNW column{}; column.mask=LVCF_WIDTH|LVCF_TEXT; column.cx=px(600); column.pszText=const_cast<wchar_t*>(L"Task"); ListView_InsertColumn(list,0,&column);
        complete=button(L"Complete",Complete); edit=button(L"Edit",Edit); star=button(L"Mark important",Star); remove=button(L"Delete",Remove);
        reminderHint=fieldLabel(L"Reminders keep working after you close this window. Exit from the tray icon to stop them.");
        statusText=CreateWindowExW(0,L"STATIC",status.c_str(),WS_CHILD|WS_VISIBLE|SS_LEFT|SS_CENTERIMAGE|SS_ENDELLIPSIS,
            0,0,0,0,window,nullptr,nullptr,nullptr);
        previousPage=button(L"Previous",PreviousPage); nextPage=button(L"Next",NextPage);
        pageText=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|WS_VISIBLE|SS_CENTER|SS_CENTERIMAGE,
            0,0,0,0,window,nullptr,nullptr,nullptr);
        surfaceBrush=CreateSolidBrush(palette.surface); canvasBrush=CreateSolidBrush(palette.canvas); railBrush=CreateSolidBrush(palette.rail); createFonts();
        applyControlTheme();
        viewport.attach(window,[this]{layout();});
        ShowWindow(cancel,SW_HIDE); refresh(false); SetFocus(input);
    }
    void place(HWND control, int x, int y, int w, int h) { viewport.place(control,x,y,w,h); }
    int searchWidthForLayout() const { return stackedSearch?rightEdge-mainX:std::min(230,(rightEdge-mainX)/2-15); }
    void applyControlTheme() {
        // Preserve native date editing, calendar geometry and system accessibility.
        for(HWND combo:{reminder,repeat,taskLists}) {
            SetWindowTheme(combo,L"",L"");
            COMBOBOXINFO info{};info.cbSize=sizeof(info);
            if(GetComboBoxInfo(combo,&info)&&info.hwndList)SetWindowTheme(info.hwndList,L"",L"");
        }
    }
    static LRESULT CALLBACK controlProcedure(HWND hwnd,UINT message,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data) {
        auto self=reinterpret_cast<Impl*>(data);
        if(message==WM_MOUSEMOVE&&self->hovered!=hwnd) {
            HWND previous=self->hovered;self->hovered=hwnd;
            if(previous)InvalidateRect(previous,nullptr,FALSE);
            TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};TrackMouseEvent(&track);
            InvalidateRect(hwnd,nullptr,FALSE);
        }
        if(message==WM_MOUSELEAVE&&self->hovered==hwnd){self->hovered=nullptr;InvalidateRect(hwnd,nullptr,FALSE);}
        if(message==WM_SETFOCUS||message==WM_KILLFOCUS||message==WM_ENABLE) {
            InvalidateRect(self->window,nullptr,FALSE);InvalidateRect(hwnd,nullptr,FALSE);
        }
        if(message==WM_NCDESTROY)RemoveWindowSubclass(hwnd,controlProcedure,1);
        return DefSubclassProc(hwnd,message,w,l);
    }
    std::wstring comboChoice(HWND combo, int index, bool compact=false) const {
        if(combo==reminder) return index>=0&&index<7?reminderNames[index]:L"";
        if(combo==repeat) return index>=0&&index<RepeatCount?repeatName(index):L"";
        if(index<0||index>=taskListCount) return L"";
        const int totals[]={counts.all,counts.today,counts.upcoming,counts.important,counts.completed};
        int count=totals[index];
        std::wstring countText=compact&&count>=1000?dayapp::number(count/1000)+L"k":dayapp::number(count);
        return std::wstring(taskListNames[index])+L" ("+countText+L")";
    }
    void updateTaskLists() {
        // Leave an open popup intact during background refreshes.
        if(SendMessageW(taskLists,CB_GETDROPPEDSTATE,0,0)) return;
        for(int i=0;i<taskListCount;++i) {
            int length=static_cast<int>(SendMessageW(taskLists,CB_GETLBTEXTLEN,i,0));
            std::vector<wchar_t> text(static_cast<std::size_t>(std::max(0,length))+1);
            if(length>=0) SendMessageW(taskLists,CB_GETLBTEXT,i,reinterpret_cast<LPARAM>(text.data()));
            std::wstring name=comboChoice(taskLists,i);
            if(name!=text.data()) {
                SendMessageW(taskLists,CB_DELETESTRING,i,0);
                SendMessageW(taskLists,CB_INSERTSTRING,i,reinterpret_cast<LPARAM>(name.c_str()));
            }
        }
        for(int i=0;i<taskListCount;++i) if(taskListFilters[i]==query.filter) SendMessageW(taskLists,CB_SETCURSEL,i,0);
        InvalidateRect(taskLists,nullptr,FALSE);
    }
    void drawCombo(const DRAWITEMSTRUCT& item) {
        bool closed=(item.itemState&ODS_COMBOBOXEDIT)!=0;
        bool selected=!closed&&(item.itemState&ODS_SELECTED);
        COLORREF background=selected?palette.selected:palette.surface;
        COLORREF foreground=selected&&palette.highContrast?palette.accentText:palette.text;
        fill(item.hDC,item.rcItem,background);
        int index=static_cast<int>(item.itemID);
        RECT r=item.rcItem;r.left+=px(12);r.right-=px(12);
        label(item.hDC,comboChoice(item.hwndItem,index),r,normal,foreground);
        if(item.itemState&ODS_FOCUS){RECT r=item.rcItem;InflateRect(&r,-px(3),-px(3));DrawFocusRect(item.hDC,&r);}
    }
    static LRESULT CALLBACK comboProcedure(HWND hwnd,UINT message,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data) {
        auto self=reinterpret_cast<Impl*>(data);
        if(message==WM_PAINT) {
            PAINTSTRUCT state{};HDC dc=BeginPaint(hwnd,&state);RECT r{};GetClientRect(hwnd,&r);
            bool enabled=IsWindowEnabled(hwnd),focus=GetFocus()==hwnd;
            bool onRail=hwnd==self->taskLists;
            fill(dc,r,onRail?self->palette.rail:self->palette.canvas);
            COLORREF background=onRail?self->palette.railSelected:enabled?self->palette.surface:self->palette.disabledSurface;
            COLORREF border=focus?(onRail?self->palette.mint:self->palette.accent):onRail?self->palette.railSelected:self->palette.line;
            rounded(dc,r,static_cast<float>(self->px(9)),background,border);
            int index=static_cast<int>(SendMessageW(hwnd,CB_GETCURSEL,0,0));
            RECT text=r;text.left+=self->px(12);text.right-=self->px(36);
            COLORREF fg=onRail?self->palette.railText:enabled?self->palette.text:self->palette.muted;
            label(dc,self->comboChoice(hwnd,index,true),text,onRail?self->bold:self->normal,fg);
            icon(dc,Icon::Chevron,static_cast<float>(r.right-self->px(27)),static_cast<float>((r.bottom-self->px(16))/2),static_cast<float>(self->px(16)),fg);
            if(focus){RECT ring=r;InflateRect(&ring,-self->px(4),-self->px(4));DrawFocusRect(dc,&ring);}
            EndPaint(hwnd,&state);return 0;
        }
        if(message==WM_ERASEBKGND)return 1;
        if(message==WM_SETFOCUS||message==WM_KILLFOCUS||message==WM_ENABLE)InvalidateRect(hwnd,nullptr,FALSE);
        if(message==WM_NCDESTROY)RemoveWindowSubclass(hwnd,comboProcedure,1);
        return DefSubclassProc(hwnd,message,w,l);
    }
    void layout() {
        RECT client{};GetClientRect(window,&client);width=MulDiv(client.right,96,dpi);
        compact=width<760;rail=width<870?180:218;
        mainX=compact?24:rail+36;rightEdge=width-(compact?24:36);
        int content=rightEdge-mainX;
        stackedSearch=content<620;stackedSchedule=content<520;bool wideSchedule=content>=700;stackedActions=content<420;
        headerY=compact?310:35;
        searchY=stackedSearch?headerY+111:headerY+22;
        int inputLabelY=stackedSearch?searchY+64:headerY+101;
        composerY=inputLabelY+29;dateY=composerY+65;
        reminderY=dateY+(stackedSchedule?67:0);
        repeatY=wideSchedule||stackedSchedule?reminderY:reminderY+67;
        hintY=repeatY+65;shortcutY=hintY+30;countY=shortcutY+27;
        int pageY=countY+(stackedSearch?27:-4);
        listTop=pageY+34;
        int footer=stackedActions?158:114;
        height=viewport.begin(window,dpi,std::max(compact?0:650,listTop+180+footer));
        if(compact) {
            place(taskListsLabel,200,12,width-224,22);place(taskLists,200,40,width-224,190);
            int toolWidth=(width-60)/2,index=0;
            for(HWND tool:{stopwatchButton,localCalendarButton,prayerButton,calendarButton,powerButton,settingsButton,about}) {
                place(tool,24+(index%2)*(toolWidth+12),100+(index/2)*44,toolWidth,36);++index;
            }
        } else {
            place(taskListsLabel,28,145,rail-48,22);place(taskLists,16,174,rail-32,190);
            int toolY=239;
            for(HWND tool:{stopwatchButton,localCalendarButton,prayerButton,calendarButton,powerButton}) {
                place(tool,16,toolY,rail-32,46);toolY+=54;
            }
            place(settingsButton,16,height-118,rail-32,46);place(about,16,height-64,rail-32,36);
        }
        int searchWidth=searchWidthForLayout(),searchX=rightEdge-searchWidth;
        place(searchLabel,searchX,searchY-25,searchWidth,18);place(search,searchX+38,searchY+10,searchWidth-54,24);
        place(inputLabel,mainX,inputLabelY,content,18);
        int actionWidth=editingId?163:124;
        place(input,mainX+18,composerY+13,content-actionWidth-48,28);
        place(add,rightEdge-(editingId?159:116),composerY+6,editingId?82:108,43);
        place(cancel,rightEdge-71,composerY+6,71,43);ShowWindow(cancel,editingId?SW_SHOW:SW_HIDE);
        dateWidth=stackedSchedule?content-132:std::min(190,content-322);timeX=mainX+dateWidth+12;
        int reminderX=stackedSchedule?mainX:timeX+132;
        place(dueDateLabel,mainX,dateY,dateWidth,18);place(dueDate,mainX+8,dateY+27,dateWidth-16,24);
        place(dueTimeLabel,timeX,dateY,120,18);place(dueTime,timeX+8,dateY+27,104,24);
        int choiceWidth=wideSchedule||stackedSchedule?(rightEdge-reminderX-12)/2:rightEdge-reminderX;
        int repeatX=wideSchedule||stackedSchedule?reminderX+choiceWidth+12:mainX,repeatWidth=wideSchedule||stackedSchedule?choiceWidth:dateWidth;
        place(reminderLabel,reminderX,reminderY,choiceWidth,18);place(reminder,reminderX,reminderY+21,choiceWidth,250);
        place(repeatLabel,repeatX,repeatY,repeatWidth,18);place(repeat,repeatX,repeatY+21,repeatWidth,250);
        place(reminderHint,mainX,hintY,content,30);
        place(list,mainX,listTop,content,height-listTop-footer);
        ListView_SetColumnWidth(list,0,std::max(px(100),px(content)-GetSystemMetrics(SM_CXVSCROLL)-2));
        int actionY=height-(stackedActions?140:96);
        if(stackedActions) {
            int buttonWidth=(content-12)/2;
            place(complete,mainX,actionY,buttonWidth,34);place(edit,mainX+buttonWidth+12,actionY,buttonWidth,34);
            place(star,mainX,actionY+44,buttonWidth,34);place(remove,mainX+buttonWidth+12,actionY+44,buttonWidth,34);
        } else {
            place(complete,mainX,actionY,90,32);place(edit,mainX+98,actionY,68,32);
            place(star,mainX+174,actionY,137,32);place(remove,mainX+319,actionY,68,32);
        }
        place(undo,rightEdge-80,height-48,80,30);place(statusText,mainX,height-49,content-92,30);
        place(previousPage,rightEdge-245,pageY,86,25);place(pageText,rightEdge-157,pageY,78,25);place(nextPage,rightEdge-76,pageY,76,25);
        RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
    }
    Task* taskAt(int index) {
        // Native accessibility providers may materialize one object per list row.
        // Expose a bounded page to Windows as well as to our own data model.
        // Drawing and accessibility callbacks never issue database queries.
        return index >= 0 && index < static_cast<int>(cache.size()) ? &cache[index] : nullptr;
    }
    TaskId selectedId() {
        Task* task=taskAt(ListView_GetNextItem(list,-1,LVNI_SELECTED)); return task?task->id:0;
    }
    void updateActions() {
        int index=ListView_GetNextItem(list,-1,LVNI_SELECTED);
        Task* task=taskAt(index);
        bool selected=task!=nullptr;
        EnableWindow(complete,selected); EnableWindow(edit,selected); EnableWindow(star,selected); EnableWindow(remove,selected); EnableWindow(undo,service.canUndo());
        SetWindowTextW(complete,task&&task->completed?L"Reopen":L"Complete");
        SetWindowTextW(star,task&&task->starred?L"Unmark important":L"Mark important");
    }
    // Follow the selected task by ID. After completing or deleting a row here, stay on
    // the same row so the next task is ready.
    void refresh(bool keepSelection = true, bool byRow = false) {
        TaskId followed=keepSelection&&!byRow?selectedId():0;
        int selection=keepSelection?ListView_GetNextItem(list,-1,LVNI_SELECTED):-1;
        refreshing=true;
        try {
            query.dayEnd=localDayEnd(currentTime());
            Counts nextCounts=repository.counts(query.dayEnd); int nextTotal=repository.count(query);
            int nextOffset=nextTotal>0?std::min(offset,((nextTotal-1)/pageSize)*pageSize):0;
            auto nextRows=nextTotal>0?repository.page(query,nextOffset,pageSize):std::vector<Task>{};
            counts=nextCounts; total=nextTotal; offset=nextOffset; cache=std::move(nextRows);
            int visibleCount=static_cast<int>(cache.size());
            if(followed) for(int i=0;i<visibleCount;++i) if(cache[i].id==followed) selection=i;
            ListView_SetItemCountEx(list,visibleCount,LVSICF_NOSCROLL);
            ListView_SetItemState(list,-1,0,LVIS_SELECTED|LVIS_FOCUSED);
            if (selection>=0 && visibleCount>0) ListView_SetItemState(list,std::min(selection,visibleCount-1),LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
            bool paged=total>pageSize;
            for(HWND control:{previousPage,nextPage,pageText})ShowWindow(control,paged?SW_SHOW:SW_HIDE);
            EnableWindow(previousPage,offset>0); EnableWindow(nextPage,offset+pageSize<total);
            std::wstring pageName=dayapp::number(offset/pageSize+1)+L" / "+dayapp::number((total+pageSize-1)/pageSize);
            SetWindowTextW(pageText,pageName.c_str());
            updateTaskLists();
            refreshing=false; updateActions(); InvalidateRect(list,nullptr,FALSE); InvalidateRect(window,nullptr,FALSE);
            calendarStatuses.clear();
            if(!calendarRepository.calendarConnection().subject.empty())
                for(const auto& task:cache)calendarStatuses.push_back(calendarRepository.calendarTaskStatus(task.id));
            calendarWindow.update();
            armReminder();
            tasksChanged();
        } catch (...) { refreshing=false; throw; }
    }
    void notice(const std::wstring& message, bool error=false) {
        status=message; failed=error;
        if (statusText) {
            SetWindowTextW(statusText,status.c_str());
            InvalidateRect(statusText,nullptr,TRUE);
            NotifyWinEvent(EVENT_OBJECT_NAMECHANGE,statusText,OBJID_CLIENT,CHILDID_SELF);
        }
        RECT footer=rect(mainX,height-56-viewport.offset(),rightEdge-mainX-92,44); InvalidateRect(window,&footer,FALSE);
    }
    void report(const std::exception& error) {
        std::wstring text;
        try { text=fromUtf8(error.what()); } catch (...) { text=L"Something went wrong. Please try again."; }
        notice(text,true);
        if (window && list) { updateActions(); InvalidateRect(window,nullptr,FALSE); }
    }
    void updateScheduleControls() {
        SYSTEMTIME date{};
        bool scheduled=dueDate && DateTime_GetSystemtime(dueDate,&date)==GDT_VALID;
        if(dueTime) EnableWindow(dueTime,scheduled);
        if(reminder) {
            EnableWindow(reminder,scheduled);
            if(!scheduled) SendMessageW(reminder,CB_SETCURSEL,0,0);
        }
        if(repeat) {
            EnableWindow(repeat,scheduled);
            if(!scheduled) SendMessageW(repeat,CB_SETCURSEL,0,0);
        }
    }
    void resetSchedule() {
        SYSTEMTIME local=localTaskTime(currentTime()+3600);
        DateTime_SetSystemtime(dueDate,GDT_VALID,&local);
        DateTime_SetSystemtime(dueDate,GDT_NONE,nullptr);
        DateTime_SetSystemtime(dueTime,GDT_VALID,&local);
        SendMessageW(reminder,CB_SETCURSEL,0,0);SendMessageW(repeat,CB_SETCURSEL,0,0);
        updateScheduleControls();
    }
    // Reminders ----------------------------------------------------------------------------
    void armReminder() {
        KillTimer(window,2);
        std::int64_t next=repository.nextReminderAt();
        if(!next) {cards.keepOnly(L"task:",{});return;}
        std::int64_t seconds=std::max<std::int64_t>(1,std::min<std::int64_t>(60,next-currentTime()));
        if(!SetTimer(window,2,static_cast<UINT>(seconds*1000),nullptr))
            throw std::runtime_error("Could not start reminders. Reopen Perch to try again.");
    }
    static std::wstring reminderKey(const Task& task) {
        return L"task:"+dayapp::number(task.id)+L":"+dayapp::number(task.dueAt)+L":"+dayapp::number(task.snoozeUntil);
    }
    // A reminder stays due until its card is answered, so exiting or a crash never loses it.
    void checkReminder() {
        KillTimer(window,2);
        try {
            auto pending=repository.dueReminders(currentTime(),32);
            std::vector<std::wstring> keys;
            for(const auto& task:pending)keys.push_back(reminderKey(task));
            cards.keepOnly(L"task:",keys);
            for(const auto& task:pending) {
                if(cards.count()>=CardStack::capacity)break;
                if(cards.contains(reminderKey(task)))continue;
                Card card;card.key=reminderKey(task);card.urgent=true;
                card.heading=task.dueAt<currentTime()-60?L"Task reminder, overdue":L"Task reminder";
                card.title=task.title;card.body=friendlyTaskTime(task.dueAt,currentTime());
                if(task.repeat)card.body+=std::wstring(L"  /  ")+repeatName(task.repeat);
                card.actions={L"Done",L"Snooze 10 min",L"Dismiss"};
                card.chosen=[this,task](int action){guard([&]{answerReminder(task,action);});};
                cards.show(std::move(card));
            }
            armReminder();
        } catch(...) { SetTimer(window,2,60000,nullptr); throw; }
    }
    void answerReminder(const Task& task,int action) {
        if(action==0) {service.toggleCompleted(task.id);calendarSync.changed();endFocusIfGone();doneUntil=GetTickCount64()+900;}
        else if(action==1)repository.snooze(task,currentTime()+600);
        else repository.markReminderDelivered(task,currentTime());
        refresh();
        if(action==0)notice(L"Task completed. Undo is here if you need it.");
        if(action==1)notice(L"Reminder snoozed for 10 minutes.");
    }
    template<class Action> void guard(Action action) {
        try {action();}catch(const std::exception& error){report(error);}
    }
    void checkPrayer() {
        PrayerAlert alert;
        if(!prayers.due(alert))return;
        auto key=L"prayer:"+dayapp::number(alert.utc);
        if(cards.contains(key))return;
        Card card;card.key=key;card.heading=L"Adhan";card.title=alert.title;card.body=alert.body;
        card.actions={L"Stop and dismiss"};card.expiresAt=GetTickCount64()+15*60000;
        card.chosen=[this,alert](int){guard([&]{prayers.stopAdhan();prayers.acknowledge(alert);});};
        if(!cards.show(std::move(card)))return;
        // Save delivery now: the Adhan must never play twice for one prayer.
        bool playing=prayers.playAdhan();
        prayers.acknowledge(alert);
        if(!playing)notice(L"The Adhan audio could not be played on this computer.",true);
    }
    // Notch --------------------------------------------------------------------------------
    void tasksChanged() {
        nearestDue=repository.nextDue(currentTime());
        if(focusTimer.active()&&focusTimer.task()) {
            try {auto title=repository.get(focusTimer.task()).title;if(title!=focusTimer.title())focusTimer.rename(title);}catch(const std::exception&){}
        }
        notch.refresh();
    }
    void endFocusIfGone() {
        if(!focusTimer.active()||!focusTimer.task())return;
        bool gone=true;
        try {gone=repository.get(focusTimer.task()).completed;}catch(const std::exception&){}
        if(gone){focusTimer.end();cards.close(L"focus");}
    }
    void everySecond() {
        auto ticks=GetTickCount64();
        if(options.synchronizeClock)googleClock.sync();
        guard([&]{prayers.tick();checkPrayer();offerStartup();});
        cards.expire(ticks);
        guard([&]{
            auto now=currentTime();
            if(query.dayEnd&&now>=query.dayEnd)refresh();
            if(nearestDue.id&&nearestDue.dueAt<=now)nearestDue=repository.nextDue(now);
            dueVisible=duePreview.update(nearestDue.id,nearestDue.dueAt,now,ticks);
            advanceFocus(ticks);
        });
        notch.tick();
    }
    std::wstring localDate() const {return civil::iso(civilDate(localTaskTime(currentTime())));}
    void advanceFocus(std::uint64_t ticks) {
        auto event=focusTimer.tick(ticks);
        if(event==FocusEvent::FocusFinished) {pendingCreditDate=localDate();pendingCreditMinutes=focusTimer.durations().focus;}
        if(event==FocusEvent::FocusFinished||event==FocusEvent::BreakFinished)announceFocus();
        // A failed write is retried here. The alert above is never repeated for it.
        if(pendingCreditMinutes) {
            repository.creditFocus(pendingCreditDate,pendingCreditMinutes);
            pendingCreditMinutes=0;focusDate.clear();
        }
    }
    void announceFocus() {
        bool rest=focusTimer.phase()==FocusPhase::BreakPrompt;
        MessageBeep(MB_ICONINFORMATION);
        if(notch.enabled())return; // The notch shows the choice without taking focus.
        Card card;card.key=L"focus";card.heading=L"Focus";
        card.title=rest?L"Nice work. Time for a break?":L"Ready for the next session?";
        card.body=focusTimer.title();
        card.actions=rest?std::vector<std::wstring>{L"Start break",L"Skip break"}:std::vector<std::wstring>{L"Start next session",L"End"};
        card.chosen=[this,rest](int action){guard([&]{
            auto now=GetTickCount64();
            if(rest){if(action==0)focusTimer.startBreak(now);else focusTimer.skip();}
            else if(action==0)focusTimer.startNext(now);else focusTimer.end();
            notchFocusChanged();
        });};
        cards.close(L"focus");cards.show(std::move(card));
    }
    void startFocusFor(const Task& task) {
        if(!settings.notch)setNotch(true);
        notch.focusSetup(task.id,task.title,window);
    }
    NotchSnapshot notchSnapshot() override {
        NotchSnapshot s;auto ticks=GetTickCount64();auto now=currentTime();
        s.open=counts.active;s.showPrayer=settings.notchPrayer&&prayers.remindersConfigured();s.prayer=prayers.summary();
        s.duePreview=dueVisible;s.dueSeconds=nearestDue.dueAt-now;s.doneFeedback=ticks<doneUntil;
        s.stopwatch=stopwatch.running()&&stopwatch.hidden();if(s.stopwatch)s.stopwatchMs=stopwatch.elapsed();
        s.focus=focusTimer.phase();s.focusPaused=focusTimer.paused();s.focusRemainingMs=focusTimer.remaining(ticks);s.focusProgress=focusTimer.progress(ticks);
        s.power=powerWindow.scheduled();if(s.power){s.powerRestart=powerWindow.restart();s.powerSeconds=powerWindow.due()-now;}
        return s;
    }
    Counts notchCounts() override {return repository.counts(query.dayEnd);}
    std::vector<Task> notchTasks(int limit) override {
        auto tasks=repository.page(Query{},0,limit);
        tasks.erase(std::remove_if(tasks.begin(),tasks.end(),[](const Task& t){return t.completed;}),tasks.end());
        return tasks;
    }
    void afterNotchChange(const std::wstring& message) {calendarSync.changed();endFocusIfGone();refresh();notice(message);}
    void notchComplete(TaskId id) override {
        auto next=service.toggleCompleted(id);
        if(!notch.open())doneUntil=GetTickCount64()+900;
        afterNotchChange(next?L"Done for now. Next: "+friendlyTaskTime(next,currentTime())+L".":L"Task completed. Undo is here if you need it.");
    }
    void notchStar(TaskId id) override {service.toggleStarred(id);refresh();notice(L"All changes saved on this device.");}
    void notchAdd(const NewTask& task) override {
        service.add(task);
        // The task is saved. A failed refresh is reported without asking for another write.
        guard([&]{afterNotchChange(L"Task saved from the notch.");});
    }
    TaskId notchDuplicate(const std::wstring& title,std::int64_t dueAt) override {return repository.findDuplicate(title,dueAt);}
    bool notchCanUndo() override {return service.canUndo();}
    void notchUndo() override {undoLast();}
    void notchOpenTask(TaskId id) override {
        restoreFromTray();
        if(id)reveal(id);
    }
    void notchOpenActivity(NotchActivity activity) override {
        switch(activity) {
        case NotchActivity::Stopwatch:stopwatch.show(window);break;
        case NotchActivity::Power:powerWindow.show(window);break;
        case NotchActivity::Prayer:prayers.show(window);break;
        case NotchActivity::Due:if(nearestDue.id)notchOpenTask(nearestDue.id);break;
        default:break;
        }
    }
    FocusTimer& notchFocus() override {return focusTimer;}
    FocusDurations notchDurations() override {return settings.focus;}
    FocusDay notchFocusToday() override {
        auto today=localDate();
        if(today!=focusDate){focusToday=repository.focusDay(today);focusDate=today;}
        return focusToday;
    }
    void notchStartFocus(TaskId id,const std::wstring& title,const FocusDurations& durations) override {
        focusTimer.start(id,title,durations,GetTickCount64());cards.close(L"focus");
        auto now=focusTimer.durations();
        if(now.focus!=settings.focus.focus||now.rest!=settings.focus.rest||now.longRest!=settings.focus.longRest) {
            settings.focus=now;guard([&]{settings.save();});
        }
    }
    void notchFocusChanged() override {cards.close(L"focus");notch.tick();}
    void notchHide() override {setNotch(false);notice(L"Notch hidden. Show it again from Settings & data or the tray icon.");}
    void setNotch(bool on) {
        settings.notch=on;notch.enable(on,window);settings.save();
    }
    // Shows a task in All tasks, on whichever page it is.
    void reveal(TaskId id) {
        Task task=repository.get(id);
        query.filter=Filter::All;query.search.clear();SetWindowTextW(search,L"");KillTimer(window,1);
        offset=(repository.position(task)/pageSize)*pageSize;
        refresh(false);
        for(int i=0;i<static_cast<int>(cache.size());++i)if(cache[i].id==id) {
            ListView_SetItemState(list,i,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);ListView_EnsureVisible(list,i,FALSE);
        }
    }
    // Undo may remove the task being edited. Keep the typed text as a new draft.
    void keepDraft() {
        if(!editingId)return;
        try {repository.get(editingId);return;}catch(const std::exception&){}
        editingId=0;SetWindowTextW(inputLabel,L"Quick add");SetWindowTextW(add,L"Add task");layout();
    }
    void cancelEdit() {
        editingId=0; SetWindowTextW(input,L""); SetWindowTextW(inputLabel,L"Quick add"); SetWindowTextW(add,L"Add task");
        resetSchedule();
        SendMessageW(input,EM_SETCUEBANNER,TRUE,reinterpret_cast<LPARAM>(L"What would you like to get done?")); layout();
    }
    void save() {
        std::wstring value=windowText(input);
        bool wasEditing=editingId!=0;
        SYSTEMTIME date{}, time{}; std::int64_t dueAt=0; int minutes=-1,rule=RepeatNone;
        if (DateTime_GetSystemtime(dueDate,&date)==GDT_VALID) {
            if (DateTime_GetSystemtime(dueTime,&time)!=GDT_VALID) throw std::invalid_argument("Choose a task time.");
            date.wHour=time.wHour; date.wMinute=time.wMinute; date.wSecond=time.wSecond; dueAt=taskTimeFromLocal(date);
            int choice=static_cast<int>(SendMessageW(reminder,CB_GETCURSEL,0,0));
            minutes=choice>=0&&choice<7?reminderOffsets[choice]:-1;
            rule=std::max(0,static_cast<int>(SendMessageW(repeat,CB_GETCURSEL,0,0)));
        }
        TaskId saved=editingId;
        if (editingId) service.edit(editingId,value,dueAt,minutes,rule); else saved=service.add(NewTask(value,dueAt,minutes,false,rule)).id;
        calendarSync.changed();
        cancelEdit();
        if (!wasEditing) {
            query.filter=Filter::All; query.search.clear(); SetWindowTextW(search,L""); KillTimer(window,1);
        }
        if (wasEditing) refresh(); else reveal(saved);
        notice(wasEditing?L"Task updated. All changes saved.":L"A little more clarity. Task saved."); SetFocus(input);
    }
    void startEdit() {
        TaskId id=selectedId(); if (!id) return;
        Task task=repository.get(id); editingId=id;
        SetWindowTextW(input,task.title.c_str()); SetWindowTextW(inputLabel,L"Edit task"); SetWindowTextW(add,L"Save");
        resetSchedule();
        if (task.dueAt) {
            SYSTEMTIME local=localTaskTime(task.dueAt);
            DateTime_SetSystemtime(dueDate,GDT_VALID,&local); DateTime_SetSystemtime(dueTime,GDT_VALID,&local);
            for (int i=0;i<7;++i) if(reminderOffsets[i]==task.reminderMinutes) SendMessageW(reminder,CB_SETCURSEL,i,0);
            SendMessageW(repeat,CB_SETCURSEL,task.repeat,0);
            updateScheduleControls();
        }
        layout(); SetFocus(input); SendMessageW(input,EM_SETSEL,0,-1);
        notice(L"Make your changes, then press Enter to save.");
    }
    void toggle(bool important) {
        TaskId id=selectedId(); if (!id) return;
        std::int64_t next=0;
        if (important) service.toggleStarred(id); else {next=service.toggleCompleted(id);endFocusIfGone();}
        if(!important)calendarSync.changed();
        refresh(true,!important&&!next);
        notice(next?L"Done for now. Next: "+friendlyTaskTime(next,currentTime())+L".":L"All changes saved on this device.");
    }
    void deleteSelected() {
        TaskId id=selectedId(); if (!id) return;
        service.remove(id);calendarSync.changed(); if (editingId==id) cancelEdit(); endFocusIfGone(); refresh(true,true); notice(L"Task deleted. Undo is here if you need it.");
    }
    void undoLast() {
        if (!service.canUndo()) return;
        service.undo();calendarSync.changed(); keepDraft(); endFocusIfGone(); refresh(); notice(L"Last change undone. All changes saved.");
    }
    void setFilter(Filter filter) {
        query.filter=filter; offset=0; refresh(false);
        ListView_EnsureVisible(list,0,FALSE); notice(L"All changes saved on this device.");
    }
    void changePage(int direction) {
        int next=offset+direction*pageSize;
        if(next<0||next>=total)return;
        offset=next; refresh(false); ListView_EnsureVisible(list,0,FALSE); SetFocus(list);
    }
    void aboutDialog() {
        std::wstring text=L"Perch 1.0\nA quiet place for what's next.\n\n"
            L"Ctrl+N  Add a task\nCtrl+Shift+N  Quick capture in the notch\nCtrl+F  Search\nF2  Edit the selected task\nSpace  Complete or reopen\nCtrl+S  Mark or unmark important\nDelete  Delete the selected task\nCtrl+Z  Undo the last task change (outside text fields)\nEscape  Cancel editing or clear search\n\n"
            L"Ctrl+Left / Ctrl+Right  Previous / next task page\nCtrl+Shift+T  Open stopwatch\nCtrl+Shift+R  Go to the first reminder card\n\n"
            L"Quick capture understands phrases such as \"Meeting tomorrow at 3pm #important\" in English and Arabic. Nothing is saved until you accept it.\n\n"
            L"Closing the window keeps reminders, focus and the notch running. Choose Exit from the tray icon to stop Perch.\nUse Settings & data for the notch, the global shortcut, Start with Windows, backups and import.\n\n"
            L"Your tasks are saved offline in:\n"+dataDirectory+L"\n\nGoogle Calendar is optional; connect it from the sidebar.\nNo account is needed for local tasks. No tracking.";
        ui::showMessage(window,L"About Perch",L"About & shortcuts",text);
    }
    void command(int id) {
        switch(id) {
        case Add:save();break;
        case Cancel:cancelEdit();notice(L"Editing cancelled.");SetFocus(input);break;
        case Undo:undoLast();break; case Edit:case EditCommand:startEdit();break;
        case Star:case StarCommand:toggle(true);break;case Remove:case DeleteCommand:deleteSelected();break;
        case Complete:case CompleteCommand:toggle(false);break;case About:aboutDialog();break;
        case PreviousPage:changePage(-1);break;case NextPage:changePage(1);break;
        case OpenStopwatch:stopwatch.show(window);break;
        case OpenPrayer:prayers.show(window);break;
        case OpenCalendar:calendarWindow.show(window);break;
        case OpenLocalCalendar:{
            SYSTEMTIME initial{},time{};
            bool useCurrentTime=DateTime_GetSystemtime(dueDate,&initial)!=GDT_VALID;
            if(useCurrentTime)GetLocalTime(&initial);
            else if(DateTime_GetSystemtime(dueTime,&time)==GDT_VALID){initial.wHour=time.wHour;initial.wMinute=time.wMinute;initial.wSecond=time.wSecond;}
            localCalendar.show(window,initial,[this](SYSTEMTIME value){
                DateTime_SetSystemtime(dueDate,GDT_VALID,&value);DateTime_SetSystemtime(dueTime,GDT_VALID,&value);
                updateScheduleControls();notice(L"Date and exact time selected. Add or save the task to keep them.");
                SetForegroundWindow(window);SetFocus(input);
            },useCurrentTime);break;}
        case OpenPower:powerWindow.show(window);break;
        case OpenSettings:{RECT r{};GetWindowRect(settingsButton,&r);settingsMenu({r.left,r.top},false);break;}
        case FocusCommand:{Task* task=taskAt(ListView_GetNextItem(list,-1,LVNI_SELECTED));if(task)startFocusFor(*task);break;}
        }
    }
    void drawButton(const DRAWITEMSTRUCT& item) {
        int id=static_cast<int>(item.CtlID); RECT r=item.rcItem;
        bool disabled=(item.itemState&ODS_DISABLED)!=0, pressed=(item.itemState&ODS_SELECTED)!=0;
        bool hot=hovered==item.hwndItem&&!disabled;
        bool onRail=id==About||id==OpenStopwatch||id==OpenCalendar||id==OpenLocalCalendar||id==OpenPower||id==OpenPrayer||id==OpenSettings;
        COLORREF background=onRail?palette.rail:palette.canvas;
        COLORREF foreground=onRail?palette.railText:palette.text;
        fill(item.hDC,r,background);
        if(id==Add) { background=disabled?palette.disabledSurface:pressed?palette.accentPressed:hot?palette.accentHover:palette.accent; foreground=palette.accentText; rounded(item.hDC,r,static_cast<float>(px(9)),background,background,false); }
        else if(pressed||hot) {
            background=onRail?palette.railSelected:pressed?palette.selected:palette.hover;
            rounded(item.hDC,r,static_cast<float>(px(9)),background,background,false);
            foreground=palette.highContrast?palette.accentText:onRail?palette.railText:palette.text;
        }
        if(!onRail&&id!=Add&&!pressed&&!hot)
            rounded(item.hDC,r,static_cast<float>(px(9)),disabled?palette.canvas:palette.surface,palette.line);
        if(disabled) foreground=onRail?palette.railMuted:palette.muted;
        int inset=px(10);
        RECT textRect=r; textRect.left+=inset;textRect.right-=inset;
        {
            std::wstring text=windowText(item.hwndItem);
            if(id==Add&&!editingId) {
                icon(item.hDC,Icon::Plus,static_cast<float>(px(12)),static_cast<float>((r.bottom-px(16))/2),static_cast<float>(px(16)),foreground);
                textRect.left+=px(21);
            }
            if(id==Remove&&!disabled) foreground=palette.danger;
            if(onRail&&id!=About) {
                Icon kind=id==OpenStopwatch?Icon::Stopwatch:id==OpenPrayer?Icon::Moon:id==OpenPower?Icon::Power:id==OpenSettings?Icon::Settings:Icon::Calendar;
                icon(item.hDC,kind,static_cast<float>(px(15)),static_cast<float>((r.bottom-px(19))/2),static_cast<float>(px(19)),foreground);
                textRect.left=px(46);
                if(id==OpenPrayer) {
                    text=L"Prayer times";
                    RECT detail=textRect;
                    textRect.bottom=r.bottom/2+px(1);
                    detail.top=textRect.bottom;
                    detail.right=r.right-px(3);
                    if(width<870)detail.left=px(40);
                    auto color=palette.highContrast?foreground:palette.mint;
                    label(item.hDC,prayers.summary(),detail,smallFont,color);
                }
                if(id==OpenCalendar&&width<870)text=L"Google sync";
                if(id==OpenPower&&width<870)text=L"Power";
                label(item.hDC,text,textRect,normal,foreground);
            } else label(item.hDC,text,textRect,id==Add?bold:smallFont,foreground,DT_CENTER);
        }
        if(item.itemState&ODS_FOCUS) { RECT focus=r;InflateRect(&focus,-px(3),-px(3));DrawFocusRect(item.hDC,&focus); }
    }
    void drawRow(NMLVCUSTOMDRAW& draw) {
        int index=static_cast<int>(draw.nmcd.dwItemSpec); Task* task=taskAt(index);if(!task)return;
        RECT r{};ListView_GetItemRect(list,index,&r,LVIR_BOUNDS);
        bool selected=(ListView_GetItemState(list,index,LVIS_SELECTED)&LVIS_SELECTED)!=0;
        COLORREF background=selected?palette.selected:palette.surface;
        COLORREF foreground=selected&&palette.highContrast?palette.accentText:palette.text;
        COLORREF secondary=selected&&palette.highContrast?palette.accentText:palette.muted;
        fill(draw.nmcd.hdc,r,palette.canvas);
        RECT row=r;row.bottom-=px(6);rounded(draw.nmcd.hdc,row,static_cast<float>(px(10)),background,background,false);
        int checkbox=px(20), cx=r.left+px(20), cy=r.top+px(22);
        RECT check={cx,cy,cx+checkbox,cy+checkbox};
        COLORREF completedColor=palette.highContrast?foreground:palette.mint;
        rounded(draw.nmcd.hdc,check,static_cast<float>(px(6)),task->completed?completedColor:background,task->completed?completedColor:secondary,true);
        if(task->completed)icon(draw.nmcd.hdc,Icon::Check,static_cast<float>(cx+px(3)),static_cast<float>(cy+px(3)),static_cast<float>(px(14)),palette.highContrast?background:palette.success);
        RECT textRect={r.left+px(56),r.top+px(10),r.right-px(64),r.top+px(34)};
        label(draw.nmcd.hdc,task->title,textRect,normal,task->completed?secondary:foreground);
        if(task->completed) {
            HGDIOBJ old=SelectObject(draw.nmcd.hdc,normal);SIZE measure{};GetTextExtentPoint32W(draw.nmcd.hdc,task->title.c_str(),static_cast<int>(task->title.size()),&measure);SelectObject(draw.nmcd.hdc,old);
            HPEN pen=CreatePen(PS_SOLID,1,secondary);old=SelectObject(draw.nmcd.hdc,pen);
            MoveToEx(draw.nmcd.hdc,textRect.left,textRect.top+px(13),nullptr);LineTo(draw.nmcd.hdc,std::min(textRect.right,textRect.left+measure.cx),textRect.top+px(13));SelectObject(draw.nmcd.hdc,old);DeleteObject(pen);
        }
        RECT meta={textRect.left,r.top+px(35),textRect.right,r.top+px(53)};
        std::wstring detail=task->dueAt ? (task->completed?L"Task time: ":task->dueAt<currentTime()?L"Overdue: ":L"Due: ")+formattedTaskTime(task->dueAt) :
            task->completed?L"Done. A little win for your day.":task->starred?L"Important  /  "+addedDate(*task):addedDate(*task);
        label(draw.nmcd.hdc,detail,meta,smallFont,secondary);
        bool hasCalendarStatus=static_cast<std::size_t>(index)<calendarStatuses.size()&&!calendarStatuses[index].empty();
        if(task->dueAt||hasCalendarStatus) {
            meta.top+=px(18);meta.bottom+=px(18);std::wstring reminder=task->dueAt?reminderDescription(*task)+(task->repeat?std::wstring(L" | ")+repeatName(task->repeat):L""):L"";
            if(hasCalendarStatus){if(!reminder.empty())reminder+=L" | ";reminder+=L"Calendar: "+calendarStatuses[index];}
            label(draw.nmcd.hdc,reminder,meta,smallFont,secondary);
        }
        icon(draw.nmcd.hdc,Icon::Star,static_cast<float>(r.right-px(41)),static_cast<float>(r.top+px(23)),static_cast<float>(px(18)),task->starred?(palette.highContrast?foreground:palette.important):secondary,task->starred);
        if(selected&&GetFocus()==list) { RECT focus=row;InflateRect(&focus,-px(3),-px(3));DrawFocusRect(draw.nmcd.hdc,&focus); }
    }
    void paint(HDC dc) {
        RECT client{};GetClientRect(window,&client);fill(dc,client,palette.canvas);
        int saved=SaveDC(dc);SetViewportOrgEx(dc,0,-px(viewport.offset()),nullptr);
        fill(dc,rect(0,0,compact?width:rail,compact?288:height),palette.rail);
        int brandY=compact?18:35;
        RECT logo=rect(24,brandY,36,36);rounded(dc,logo,static_cast<float>(px(11)),palette.accent,palette.accent,false);
        icon(dc,Icon::Check,static_cast<float>(px(32)),static_cast<float>(px(brandY+8)),static_cast<float>(px(20)),palette.accentText);
        label(dc,L"Perch",rect(70,brandY,rail-78,36),brand,palette.railText);
        label(dc,L"A quiet place for what's next.",rect(24,compact?62:83,compact?172:rail-32,22),smallFont,palette.railMuted);
        if(!compact) {
            fill(dc,rect(24,122,rail-48,1),palette.railSelected);
        }
        int content=rightEdge-mainX;
        int view=0;for(int i=0;i<taskListCount;++i)if(taskListFilters[i]==query.filter)view=i;
        static const wchar_t* taglines[]={L"Make room for what matters.",L"What needs you now.",L"Coming up, soonest first.",L"A little space for what matters most.",L"Small wins. Real progress."};
        std::wstring heading=taskListNames[view];
        label(dc,heading,rect(mainX,headerY,stackedSearch?content:content-searchWidthForLayout()-24,44),title,palette.text);
        label(dc,taglines[view],rect(mainX,headerY+50,content,24),normal,palette.muted);
        int searchWidth=searchWidthForLayout();
        RECT searchBox=rect(rightEdge-searchWidth,searchY,searchWidth,44);rounded(dc,searchBox,static_cast<float>(px(9)),palette.surface,GetFocus()==search?palette.accent:palette.line);
        icon(dc,Icon::Search,static_cast<float>(searchBox.left+px(12)),static_cast<float>(searchBox.top+px(13)),static_cast<float>(px(18)),palette.muted);
        rounded(dc,rect(mainX,composerY,content,55),static_cast<float>(px(11)),palette.surface,GetFocus()==input?palette.accent:palette.line);
        rounded(dc,rect(mainX,dateY+21,dateWidth,36),static_cast<float>(px(9)),palette.surface,GetFocus()==dueDate?palette.accent:palette.line);
        rounded(dc,rect(timeX,dateY+21,120,36),static_cast<float>(px(9)),IsWindowEnabled(dueTime)?palette.surface:palette.disabledSurface,GetFocus()==dueTime?palette.accent:palette.line);
        label(dc,editingId?L"Enter to save  /  Escape to cancel":L"Enter to add  /  F2 to edit  /  Space to complete",rect(mainX+2,shortcutY,content-2,22),smallFont,palette.muted);
        std::wstring countText=dayapp::number(total)+(total==1?L" task":L" tasks");
        if(!query.search.empty())countText+=L" found";
        else if(query.filter==Filter::All)countText+=L"  /  "+dayapp::number(counts.active)+L" left to do";
        label(dc,countText,rect(mainX,countY,content-(!stackedSearch&&total>pageSize?260:0),20),smallFont,palette.muted);
        if(total==0) {
            // The empty list stays focusable and accessible. Its empty-state copy
            // is drawn by its own WM_PAINT handler below, not behind a child HWND.
            SetWindowTextW(list,query.search.empty()?L"Tasks: no tasks in this view":L"Tasks: no matching tasks");
        } else SetWindowTextW(list,L"Tasks");
        fill(dc,rect(mainX,height-58,rightEdge-mainX,1),palette.line);
        RestoreDC(dc,saved);
    }
    void drawEmpty(HDC dc) {
        RECT r{};GetClientRect(list,&r);fill(dc,r,palette.canvas);
        int w=MulDiv(r.right,96,dpi),h=MulDiv(r.bottom,96,dpi),center=w/2;
        int top=std::max(15,h/2-70);
        RECT mark=rect(center-22,top,44,44);rounded(dc,mark,static_cast<float>(px(14)),palette.selected,palette.selected,false);
        icon(dc,query.search.empty()?Icon::Check:Icon::Search,static_cast<float>(px(center-11)),static_cast<float>(px(top+11)),static_cast<float>(px(22)),palette.highContrast?palette.accentText:palette.accent);
        std::wstring heading,body;
        if(!query.search.empty()){heading=L"No matches, just yet.";body=L"Try another word, or press Escape to clear search.";}
        else if(query.filter==Filter::Today){heading=L"Nothing due today.";body=L"Tasks with a date for today, or overdue, appear here.";}
        else if(query.filter==Filter::Upcoming){heading=L"Nothing scheduled ahead.";body=L"Give a task a date to see it here.";}
        else if(query.filter==Filter::Important){heading=L"Make space for your priorities.";body=L"Star a task to keep it close at hand.";}
        else if(query.filter==Filter::Completed){heading=L"Your small wins belong here.";body=L"Complete a task and watch your progress grow.";}
        else {heading=L"Start small. Make it happen.";body=L"Add your first task above. The rest can wait.";}
        label(dc,heading,rect(10,top+59,w-20,27),bold,palette.text,DT_CENTER);
        label(dc,body,rect(10,top+89,w-20,24),smallFont,palette.muted,DT_CENTER);
    }
    static LRESULT CALLBACK listProcedure(HWND hwnd,UINT message,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data) {
        auto self=reinterpret_cast<Impl*>(data);
        if(message==WM_PAINT&&self->total==0){PAINTSTRUCT paint{};HDC dc=BeginPaint(hwnd,&paint);self->drawEmpty(dc);EndPaint(hwnd,&paint);return 0;}
        if(message==WM_ERASEBKGND&&self->total==0)return 1;
        if(message==WM_NCDESTROY)RemoveWindowSubclass(hwnd,listProcedure,1);
        return DefSubclassProc(hwnd,message,w,l);
    }
    struct MenuEntry {
        struct { DWORD signature, length; LPWSTR text; } accessibility;
        const wchar_t* text;
        const wchar_t* shortcut;
        Icon glyph;
    };
    void drawMenu(const DRAWITEMSTRUCT& item) {
        auto entry=reinterpret_cast<MenuEntry*>(item.itemData);if(!entry)return;
        bool selected=(item.itemState&ODS_SELECTED)!=0;
        fill(item.hDC,item.rcItem,palette.surface);
        RECT r=item.rcItem;InflateRect(&r,-px(3),-px(2));
        if(selected)rounded(item.hDC,r,static_cast<float>(px(7)),palette.selected,palette.selected,false);
        COLORREF fg=selected&&palette.highContrast?palette.accentText:item.itemID==DeleteCommand?palette.danger:palette.text;
        icon(item.hDC,entry->glyph,static_cast<float>(r.left+px(10)),static_cast<float>(r.top+px(8)),static_cast<float>(px(18)),fg);
        RECT text=r;text.left+=px(40);text.right-=px(76);label(item.hDC,entry->text,text,normal,fg);
        text=r;text.left=text.right-px(70);text.right-=px(12);
        label(item.hDC,entry->shortcut,text,smallFont,selected&&palette.highContrast?palette.accentText:palette.muted,DT_RIGHT);
    }
    void contextMenu(LPARAM coordinates) {
        if(!selectedId())return;
        POINT point={GET_X_LPARAM(coordinates),GET_Y_LPARAM(coordinates)};
        if(point.x==-1&&point.y==-1){RECT r{};int index=ListView_GetNextItem(list,-1,LVNI_SELECTED);ListView_GetItemRect(list,index,&r,LVIR_BOUNDS);point={r.left+px(50),r.bottom};ClientToScreen(list,&point);}
        HMENU menu=CreatePopupMenu();
        Task* task=taskAt(ListView_GetNextItem(list,-1,LVNI_SELECTED));
        // MSAAMENUINFO layout keeps owner-drawn menu names available to Windows.
        MenuEntry entries[]={
            {{0xAA0DF00D,0,nullptr},task&&task->completed?L"Reopen task":L"Complete task",L"Space",Icon::Check},
            {{0xAA0DF00D,0,nullptr},task&&task->starred?L"Unmark important":L"Mark important",L"Ctrl+S",Icon::Star},
            {{0xAA0DF00D,0,nullptr},L"Start focus",L"",Icon::Stopwatch},
            {{0xAA0DF00D,0,nullptr},L"Edit task",L"F2",Icon::Pencil},
            {{0xAA0DF00D,0,nullptr},L"Delete task",L"Delete",Icon::Trash}};
        const int commands[]={CompleteCommand,StarCommand,FocusCommand,EditCommand,DeleteCommand};
        bool finished=task&&task->completed;
        MENUINFO info{};info.cbSize=sizeof(info);info.fMask=MIM_BACKGROUND;info.hbrBack=surfaceBrush;SetMenuInfo(menu,&info);
        for(int i=0;i<5;++i) {
            if(finished&&commands[i]==FocusCommand)continue;
            if(i==4)AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
            entries[i].accessibility.length=static_cast<DWORD>(std::wcslen(entries[i].text));
            entries[i].accessibility.text=const_cast<wchar_t*>(entries[i].text);
            AppendMenuW(menu,MF_OWNERDRAW,commands[i],reinterpret_cast<LPCWSTR>(&entries[i]));
        }
        int action=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,point.x,point.y,0,window,nullptr);DestroyMenu(menu);
        if(action)command(action);
    }
    LRESULT notify(NMHDR* header) {
        if(header->hwndFrom==dueDate && header->code==DTN_DATETIMECHANGE) { updateScheduleControls(); return 0; }
        if(header->hwndFrom==dueDate && header->code==DTN_DROPDOWN) { SendMessageW(reinterpret_cast<HWND>(DateTime_GetMonthCal(dueDate)),0x1000+28,CAL_GREGORIAN,0); return 0; } // MCM_SETCALID (older MinGW headers)
        if(header->hwndFrom!=list)return 0;
        switch(header->code) {
        case LVN_GETDISPINFOW: {
            auto info=reinterpret_cast<NMLVDISPINFOW*>(header);
            if(info->item.mask&LVIF_TEXT) {
                Task* task=taskAt(info->item.iItem);
                std::wstring accessible=task?task->title+(task->completed?L", completed":L", not completed")+(task->starred?L", important":L""):L"";
                if(task&&task->dueAt) accessible+=L", task time "+formattedTaskTime(task->dueAt)+L", "+reminderDescription(*task)+(task->repeat?std::wstring(L", ")+repeatName(task->repeat):L"");
                if(task&&static_cast<std::size_t>(info->item.iItem)<calendarStatuses.size()&&!calendarStatuses[info->item.iItem].empty())accessible+=L", Calendar: "+calendarStatuses[info->item.iItem];
                if(info->item.pszText&&info->item.cchTextMax>0) lstrcpynW(info->item.pszText,accessible.c_str(),info->item.cchTextMax);
            } return 0;
        }
        case NM_CUSTOMDRAW: {
            auto draw=reinterpret_cast<NMLVCUSTOMDRAW*>(header);
            if(draw->nmcd.dwDrawStage==CDDS_PREPAINT)return CDRF_NOTIFYITEMDRAW;
            if(draw->nmcd.dwDrawStage==CDDS_ITEMPREPAINT){drawRow(*draw);return CDRF_SKIPDEFAULT;}return CDRF_DODEFAULT;
        }
        case LVN_ITEMCHANGED:if(!refreshing)updateActions();return 0;
        case NM_CLICK: {
            auto action=reinterpret_cast<NMITEMACTIVATE*>(header);if(action->iItem<0)return 0;
            RECT r{};ListView_GetItemRect(list,action->iItem,&r,LVIR_BOUNDS);
            ListView_SetItemState(list,action->iItem,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
            if(action->ptAction.x<r.left+px(49))toggle(false);
            else if(action->ptAction.x>r.right-px(55))toggle(true);
            return 0;
        }
        case NM_DBLCLK: { auto action=reinterpret_cast<NMITEMACTIVATE*>(header);
            if(action->iItem>=0) {RECT r{};ListView_GetItemRect(list,action->iItem,&r,LVIR_BOUNDS);
                if(action->ptAction.x>=r.left+px(49)&&action->ptAction.x<=r.right-px(55))startEdit();}return 0;}
        }
        return 0;
    }
    bool translate(MSG& message) {
        // The notch and cards are separate windows; workspace shortcuts must not reach them.
        if(cards.translate(message)||notch.translate(message))return true;
        if(prayers.translate(message))return true;
        if(localCalendar.translate(message))return true;
        if(powerWindow.translate(message))return true;
        if(calendarWindow.translate(message))return true;
        if(stopwatch.translate(message))return true;
        if(message.message!=WM_KEYDOWN)return false;
        bool ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0;
        if(ctrl&&(GetKeyState(VK_SHIFT)&0x8000)&&message.wParam=='T'){stopwatch.show(window);return true;}
        if(ctrl&&(GetKeyState(VK_SHIFT)&0x8000)&&message.wParam=='N'){notch.capture(window);return true;}
        if(ctrl&&(GetKeyState(VK_SHIFT)&0x8000)&&message.wParam=='R'){cards.focusFirst();return true;}
        HWND focused=GetFocus();
        if(ctrl&&message.wParam=='N'){if(editingId)cancelEdit();SetFocus(input);return true;}
        if(ctrl&&message.wParam=='F'){SetFocus(search);SendMessageW(search,EM_SETSEL,0,-1);return true;}
        if(ctrl&&message.wParam=='Z'&&focused!=input&&focused!=search){undoLast();return true;}
        if(message.wParam==VK_ESCAPE){
            if(((focused==reminder||focused==repeat||focused==taskLists)&&SendMessageW(focused,CB_GETDROPPEDSTATE,0,0))||
               (focused==dueDate&&DateTime_GetMonthCal(dueDate)))return false;
            if(editingId){cancelEdit();notice(L"Editing cancelled.");}
            else if(!windowText(search).empty()){SetWindowTextW(search,L"");KillTimer(window,1);query.search.clear();offset=0;refresh(false);}
            SetFocus(input);return true;
        }
        if(message.wParam==VK_RETURN&&focused==input){save();return true;}
        if(focused==list){
            if(ctrl&&message.wParam==VK_RIGHT){changePage(1);return true;}
            if(ctrl&&message.wParam==VK_LEFT){changePage(-1);return true;}
            if(message.wParam==VK_SPACE){toggle(false);return true;}
            if(message.wParam==VK_DELETE){deleteSelected();return true;}
            if(message.wParam==VK_F2||message.wParam==VK_RETURN){startEdit();return true;}
            if(ctrl&&message.wParam=='S'){toggle(true);return true;}
        }
        return false;
    }
    // Tray, settings and data --------------------------------------------------------------
    void started() {
        if(!tray.add(window)&&startHidden)PostMessageW(window,restorePerchMessage,0,0); // never run unreachable
        if(settings.shortcut&&!registerShortcut(settings.shortcut))
            notice(std::wstring(captureShortcuts()[settings.shortcut].name)+L" is used by another app. Choose another in Settings & data.",true);
        if(settings.notch)notch.enable(true,window);
        if(options.installed&&!settings.importOffered)offerImport();
    }
    bool registerShortcut(int choice) {
        if(hotkeyRegistered){UnregisterHotKey(window,captureHotkey);hotkeyRegistered=false;}
        if(choice<=0)return true;
        auto shortcut=captureShortcuts()[choice];
        hotkeyRegistered=RegisterHotKey(window,captureHotkey,shortcut.modifiers|0x4000 /* MOD_NOREPEAT */,shortcut.key)!=FALSE;
        return hotkeyRegistered;
    }
    void chooseShortcut(int choice) {
        if(choice<0||choice>=captureShortcutCount)return;
        if(!registerShortcut(choice)) {
            registerShortcut(settings.shortcut);
            ui::showMessage(window,L"Quick capture shortcut",L"That shortcut is already in use",
                std::wstring(captureShortcuts()[choice].name)+L" belongs to another app. Choose a different shortcut in Settings & data.\n\nCtrl+Shift+N and the + in the notch still work.",true);
            return;
        }
        settings.shortcut=choice;settings.save();
        notice(choice?std::wstring(L"Press ")+captureShortcuts()[choice].name+L" in any app to capture a task.":L"Global capture shortcut turned off.");
    }
    static std::wstring tandoneDatabase() {
        wchar_t path[MAX_PATH]{};
        if(FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,path)))return {};
        auto file=std::wstring(path)+L"\\Daylight\\tasks.db";
        return GetFileAttributesW(file.c_str())==INVALID_FILE_ATTRIBUTES?L"":file;
    }
    void offerImport() {
        auto source=tandoneDatabase();
        if(source.empty()||repository.counts().all)return;
        Card card;card.key=L"import";card.heading=L"Welcome to Perch";card.title=L"Bring your Tandone tasks?";
        card.body=L"Perch copies them into its own database. Tandone keeps its tasks.";
        card.actions={L"Copy tasks",L"Not now"};
        card.chosen=[this,source](int action){guard([&]{
            settings.importOffered=true;settings.save();
            if(action==0)importFrom(source);
        });};
        cards.show(std::move(card));
    }
    void offerStartup() {
        if(!options.installed||settings.startupOffered||!prayers.remindersEnabled()||cards.contains(L"import"))return;
        settings.startupOffered=true;settings.save();
        if(startup.enabled(currentExecutable()))return;
        Card card;card.key=L"startup";card.heading=L"Adhan reminders";card.title=L"Start Perch with Windows?";
        card.body=L"Reminders only play while Perch is running.";card.actions={L"Start with Windows",L"Not now"};
        card.chosen=[this](int action){if(action==0)guard([&]{startup.set(true,currentExecutable());notice(L"Perch will start with Windows.");});};
        cards.show(std::move(card));
    }
    void importFrom(const std::wstring& source) {
        int added=repository.importTasks(source);calendarSync.changed();refresh(false);
        notice(added?L"Copied "+dayapp::number(added)+(added==1?L" task.":L" tasks."):L"Every task in that file is already here.");
    }
    bool chooseFile(bool save,const wchar_t* title,const wchar_t* filter,const wchar_t* extension,std::wstring& path) {
        std::vector<wchar_t> buffer(32768);
        lstrcpynW(buffer.data(),path.c_str(),static_cast<int>(buffer.size()));
        OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=IsWindowVisible(window)?window:nullptr;
        dialog.lpstrFilter=filter;dialog.lpstrFile=buffer.data();dialog.nMaxFile=static_cast<DWORD>(buffer.size());
        dialog.lpstrTitle=title;dialog.lpstrDefExt=extension;
        dialog.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_HIDEREADONLY|(save?OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST:OFN_FILEMUSTEXIST);
        if(!(save?GetSaveFileNameW(&dialog):GetOpenFileNameW(&dialog)))return false;
        path=buffer.data();return true;
    }
    void backupData() {
        std::wstring path=L"Perch backup "+localDate()+L".db";
        if(!chooseFile(true,L"Back up tasks",L"Task database (*.db)\0*.db\0",L"db",path))return;
        repository.backup(path);notice(L"Backup saved to "+path);
    }
    void importData() {
        std::wstring path;
        if(!chooseFile(false,L"Import tasks from Perch or Tandone",L"Task database (*.db)\0*.db;*-backup\0All files\0*.*\0",L"db",path))return;
        importFrom(path);
    }
    void exportData() {
        std::wstring path=L"Perch tasks "+localDate()+L".csv";
        if(!chooseFile(true,L"Export tasks",L"Spreadsheet (*.csv)\0*.csv\0",L"csv",path))return;
        auto csv=repository.exportCsv();
        FILE* file=_wfopen(path.c_str(),L"wb");
        if(!file)throw std::runtime_error("Could not create that file. Choose another folder.");
        bool written=std::fwrite(csv.data(),1,csv.size(),file)==csv.size();
        if(std::fclose(file)||!written)throw std::runtime_error("Could not finish writing the export. Check free space and try again.");
        notice(L"Tasks exported to "+path);
    }
    // One menu for the sidebar button and the tray icon, so neither can fall behind.
    void settingsMenu(POINT point,bool fromTray) {
        HMENU menu=CreatePopupMenu(),shortcuts=CreatePopupMenu();
        if(!menu||!shortcuts)return;
        auto item=[&](int id,const wchar_t* text,bool checked=false,bool enabled=true) {
            AppendMenuW(menu,MF_STRING|(checked?MF_CHECKED:0)|(enabled?0:MF_GRAYED),id,text);
        };
        auto separator=[&]{AppendMenuW(menu,MF_SEPARATOR,0,nullptr);};
        if(fromTray) {
            item(OpenWindow,L"Open Perch");SetMenuDefaultItem(menu,OpenWindow,FALSE);
            item(QuickCapture,L"Quick capture");separator();
        }
        item(ToggleNotch,L"Show notch",settings.notch);
        item(ToggleNotchPrayer,L"Show next prayer in the notch",settings.notchPrayer);
        for(int i=0;i<captureShortcutCount;++i)AppendMenuW(shortcuts,MF_STRING|(settings.shortcut==i?MF_CHECKED:0),ShortcutBase+i,captureShortcuts()[i].name);
        AppendMenuW(menu,MF_POPUP|MF_STRING,reinterpret_cast<UINT_PTR>(shortcuts),L"Quick capture shortcut");
        item(ToggleStartup,options.installed?L"Start with Windows":L"Start with Windows (not for portable copies)",options.installed&&startup.enabled(currentExecutable()),options.installed);
        separator();
        item(BackupCommand,L"Back up tasks...");item(ImportCommand,L"Import tasks...");item(ExportCommand,L"Export to a spreadsheet...");item(OpenDataFolder,L"Open data folder");
        separator();item(ExitWindow,L"Exit Perch");
        SetForegroundWindow(window);
        int choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON|(fromTray?0:TPM_BOTTOMALIGN),point.x,point.y,0,window,nullptr);
        DestroyMenu(menu);PostMessageW(window,WM_NULL,0,0);
        settingsCommand(choice);
    }
    void settingsCommand(int choice) {
        switch(choice) {
        case OpenWindow:restoreFromTray();break;
        case QuickCapture:notch.capture(window);break;
        case ToggleNotch:setNotch(!settings.notch);notice(settings.notch?L"The notch is at the top of this screen.":L"Notch hidden.");break;
        case ToggleNotchPrayer:
            settings.notchPrayer=!settings.notchPrayer;settings.save();notch.refresh();
            if(settings.notchPrayer&&!prayers.remindersConfigured()){notice(L"Set your city in Prayer times to show the next prayer.");prayers.show(window);}
            break;
        case ToggleStartup:{
            auto executable=currentExecutable();bool on=!startup.enabled(executable);startup.set(on,executable);
            notice(on?L"Perch will start with Windows.":L"Perch will no longer start with Windows.");break;}
        case BackupCommand:backupData();break;
        case ImportCommand:importData();break;
        case ExportCommand:exportData();break;
        case OpenDataFolder:ShellExecuteW(window,L"open",dataDirectory.c_str(),nullptr,nullptr,SW_SHOWNORMAL);break;
        case ExitWindow:askToExit();break;
        default:if(choice>=ShortcutBase)chooseShortcut(choice-ShortcutBase);
        }
    }
    void restoreFromTray() {
        ShowWindow(window,IsIconic(window)?SW_RESTORE:SW_SHOW);
        SetForegroundWindow(window);
    }
    static BOOL CALLBACK hideOwnedWindow(HWND child,LPARAM owner) {
        if(child==reinterpret_cast<HWND>(owner)||GetWindow(child,GW_OWNER)==reinterpret_cast<HWND>(owner))ShowWindow(child,SW_HIDE);
        return TRUE;
    }
    // Closing only puts the workspace away. Reminders, focus, power schedules and the notch continue.
    void closeToTray() {
        if(!tray.active()&&!tray.add(window)){ShowWindow(window,SW_MINIMIZE);return;}
        EnumThreadWindows(GetCurrentThreadId(),hideOwnedWindow,reinterpret_cast<LPARAM>(window));
        if(settings.trayHintShown)return;
        Card card;card.key=L"hint";card.heading=L"Perch";card.title=L"Perch is still running";
        card.body=L"Reminders, focus and the notch continue. Use the tray icon to reopen or exit.";card.actions={L"Got it"};
        card.expiresAt=GetTickCount64()+12000;cards.show(std::move(card));
        settings.trayHintShown=true;settings.save();
    }
    void askToExit() {
        std::wstring active;
        if(powerWindow.scheduled())active+=L"The scheduled "+std::wstring(powerWindow.restart()?L"restart":L"shutdown")+L" will be canceled.\n";
        if(focusTimer.active())active+=L"Your focus session will end.\n";
        if(stopwatch.running())active+=L"The stopwatch will stop and its laps will be lost.\n";
        if(!active.empty()&&!ui::confirmMessage(IsWindowVisible(window)?window:nullptr,L"Exit Perch",L"Exit and stop what's running?",active+L"\nTask and Adhan reminders pause until you open Perch again."))return;
        exitNow();
    }
    void exitNow() {powerWindow.cancelForExit();DestroyWindow(window);}
    LRESULT dispatch(UINT message,WPARAM w,LPARAM l) {
        if(taskbarCreated&&message==taskbarCreated){tray.shellRestarted();tray.add(window);return 0;}
        switch(message) {
        case WM_CREATE: {
            dpi=ui::windowDpi(window);
            controls();SetWindowSubclass(list,listProcedure,1,reinterpret_cast<DWORD_PTR>(this));layout();calendarSync.attach(window);
            if(options.synchronizeClock)googleClock.sync();
            if(!SetTimer(window,4,1000,nullptr))throw std::runtime_error("Could not start reminders and automatic clock synchronization.");
            started();return 0;
        }
        case WM_SIZE:if(list&&w!=SIZE_MINIMIZED)layout();return 0;
        case WM_GETMINMAXINFO:ui::minimumClientSize(window,l,dpi,420,280);return 0;
        case WM_DPICHANGED: {
            dpi=HIWORD(w);createFonts();auto r=reinterpret_cast<RECT*>(l);SetWindowPos(window,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);layout();return 0;}
        case WM_SETTINGCHANGE: {
            palette=Palette{};palette.update();DeleteObject(surfaceBrush);surfaceBrush=CreateSolidBrush(palette.surface);
            DeleteObject(canvasBrush);canvasBrush=CreateSolidBrush(palette.canvas);
            DeleteObject(railBrush);railBrush=CreateSolidBrush(palette.rail);
            ListView_SetBkColor(list,palette.canvas);ListView_SetTextBkColor(list,palette.canvas);ListView_SetTextColor(list,palette.text);applyControlTheme();
            RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_ERASE);return 0;}
        case WM_COMMAND:
            if(LOWORD(w)==exitPerchCommand){exitNow();return 0;}
            if(LOWORD(w)==TaskLists&&(HIWORD(w)==CBN_SELENDOK||
               (HIWORD(w)==CBN_SELCHANGE&&!SendMessageW(taskLists,CB_GETDROPPEDSTATE,0,0)))) {
                int choice=static_cast<int>(SendMessageW(taskLists,CB_GETCURSEL,0,0));
                if(choice>=0&&choice<taskListCount&&query.filter!=taskListFilters[choice]) setFilter(taskListFilters[choice]);
                return 0;
            }
            if(LOWORD(w)==TaskLists&&HIWORD(w)==CBN_CLOSEUP){PostMessageW(window,updateTaskListsMessage,0,0);return 0;}
            if((LOWORD(w)==Input||LOWORD(w)==Search)&&(HIWORD(w)==EN_SETFOCUS||HIWORD(w)==EN_KILLFOCUS))InvalidateRect(window,nullptr,FALSE);
            if(LOWORD(w)==Search&&HIWORD(w)==EN_CHANGE){SetTimer(window,1,180,nullptr);return 0;}
            if(HIWORD(w)==BN_CLICKED)command(LOWORD(w));
            return 0;
        case updateTaskListsMessage:updateTaskLists();return 0;
        case restorePerchMessage:restoreFromTray();return 0;
        case trayMessage:
            if(LOWORD(l)==NIN_SELECT||LOWORD(l)==NIN_KEYSELECT||LOWORD(l)==WM_LBUTTONDBLCLK)restoreFromTray();
            else if(LOWORD(l)==WM_CONTEXTMENU){POINT point{};GetCursorPos(&point);settingsMenu(point,true);}
            return 0;
        case WM_HOTKEY:if(w==captureHotkey)notch.capture(window);return 0;
        case WM_TIMER:
            if(w==1){KillTimer(window,1);query.search=windowText(search);offset=0;refresh(false);}
            else if(w==2)checkReminder();
            else if(w==4)everySecond();
            else if(w==CalendarSyncService::timerId){calendarSync.tick();calendarWindow.update();if(!calendarSync.busy())refresh();}
            return 0;
        case CalendarSyncService::completedMessage:calendarSync.completed();calendarWindow.update();refresh();return 0;
        case WM_TIMECHANGE:armReminder();calendarSync.changed();if(options.synchronizeClock)googleClock.sync(ClockSync::Refresh);return 0;
        case WM_POWERBROADCAST:
            if(w==PBT_APMSUSPEND){focusTimer.pause(GetTickCount64());notch.tick();}
            if(w==PBT_APMRESUMEAUTOMATIC){armReminder();calendarSync.changed();if(options.synchronizeClock)googleClock.sync(ClockSync::Refresh);}return TRUE;
        case WM_MEASUREITEM: {
            auto item=reinterpret_cast<MEASUREITEMSTRUCT*>(l);
            if(item->CtlType==ODT_COMBOBOX){item->itemHeight=px(item->CtlID==TaskLists?38:34);return TRUE;}
            if(item->CtlType==ODT_MENU){item->itemWidth=px(260);item->itemHeight=px(38);return TRUE;}
            break; }
        case WM_DRAWITEM: {
            auto item=reinterpret_cast<DRAWITEMSTRUCT*>(l);
            if(item->CtlType==ODT_COMBOBOX)drawCombo(*item);
            else if(item->CtlType==ODT_MENU)drawMenu(*item);
            else drawButton(*item);
            return TRUE;}
        case WM_NOTIFY:return notify(reinterpret_cast<NMHDR*>(l));
        case WM_CONTEXTMENU:if(reinterpret_cast<HWND>(w)==list){contextMenu(l);return 0;}break;
        case WM_CTLCOLOREDIT: {
            HDC dc=reinterpret_cast<HDC>(w);SetTextColor(dc,palette.text);SetBkColor(dc,palette.surface);return reinterpret_cast<LRESULT>(surfaceBrush);}
        case WM_CTLCOLORLISTBOX: { HDC dc=reinterpret_cast<HDC>(w);SetTextColor(dc,palette.text);SetBkColor(dc,palette.surface);return reinterpret_cast<LRESULT>(surfaceBrush); }
        case WM_CTLCOLORSTATIC: {
            if(reinterpret_cast<HWND>(l)==taskListsLabel) {
                HDC dc=reinterpret_cast<HDC>(w);SetTextColor(dc,palette.railText);SetBkColor(dc,palette.rail);return reinterpret_cast<LRESULT>(railBrush);
            }
            HDC dc=reinterpret_cast<HDC>(w);SetTextColor(dc,reinterpret_cast<HWND>(l)==statusText&&failed?palette.danger:palette.muted);
            SetBkColor(dc,palette.canvas);return reinterpret_cast<LRESULT>(canvasBrush);}
        case WM_PAINT: { PAINTSTRUCT paintState{};HDC dc=BeginPaint(window,&paintState);paint(dc);EndPaint(window,&paintState);return 0;}
        case WM_ERASEBKGND:return 1;
        case WM_SETFOCUS:if(input)SetFocus(input);return 0;
        case WM_CLOSE:closeToTray();return 0;
        case WM_QUERYENDSESSION:return TRUE;
        case WM_ENDSESSION:if(w)exitNow();return 0;
        case WM_DESTROY:notch.enable(false,nullptr);cards.clear();prayers.stopAdhan();registerShortcut(0);tray.remove();KillTimer(window,1);KillTimer(window,2);KillTimer(window,4);KillTimer(window,CalendarSyncService::timerId);PostQuitMessage(0);return 0;
        }
        return DefWindowProcW(window,message,w,l);
    }
    static LRESULT CALLBACK procedure(HWND hwnd,UINT message,WPARAM w,LPARAM l) {
        auto self=reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        if(message==WM_NCCREATE){self=static_cast<Impl*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);self->window=hwnd;SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));}
        if(!self)return DefWindowProcW(hwnd,message,w,l);
        try{return self->dispatch(message,w,l);}
        catch(const std::exception& error){
            if(message==WM_CREATE){ui::showMessage(hwnd,L"Perch could not start",L"Could not open your tasks",fromUtf8(error.what()),true);return -1;}
            self->report(error);return 0;
        }
    }
};
MainWindow::MainWindow(SqliteRepository& repository,std::wstring directory,std::unique_ptr<CalendarGateway> gateway,AppOptions options)
    :impl_(new Impl(repository,std::move(directory),std::move(gateway),options)){}
MainWindow::~MainWindow()=default;
HWND MainWindow::create(HINSTANCE instance,int showCommand) {
    impl_->startHidden=showCommand==SW_HIDE;
    WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.lpfnWndProc=Impl::procedure;wc.hInstance=instance;
    wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));wc.hIconSm=wc.hIcon;wc.lpszClassName=L"Perch.MainWindow";
    if(!RegisterClassExW(&wc))throw std::runtime_error("Could not register the Perch window.");
    HDC dc=GetDC(nullptr);int dpi=GetDeviceCaps(dc,LOGPIXELSX);ReleaseDC(nullptr,dc);
    int w=MulDiv(1100,dpi,96),h=MulDiv(790,dpi,96);
    RECT work{};SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);w=std::min(w,static_cast<int>(work.right-work.left));h=std::min(h,static_cast<int>(work.bottom-work.top));
    HWND window=CreateWindowExW(WS_EX_CONTROLPARENT,wc.lpszClassName,L"Perch",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN|WS_VSCROLL,
        work.left+(work.right-work.left-w)/2,work.top+(work.bottom-work.top-h)/2,w,h,nullptr,nullptr,instance,impl_.get());
    if(!window)throw std::runtime_error("Could not create the Perch window.");
    ShowWindow(window,showCommand);UpdateWindow(window);if(showCommand!=SW_HIDE)SetFocus(impl_->input);return window;
}
bool MainWindow::translate(MSG& message) {
    try {return impl_->translate(message);} catch(const std::exception& error){impl_->report(error);return true;}
}
}
