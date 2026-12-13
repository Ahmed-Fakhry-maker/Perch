#include "window.h"
#include "stopwatch_window.h"
#include "calendar_window.h"
#include "local_calendar_window.h"
#include "prayer_window.h"
#include "power_window.h"
#include "theme.h"
#include "motion.h"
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
#include <map>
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
               PreviousPage = 301, NextPage, OpenStopwatch, OpenCalendar, OpenPower, OpenLocalCalendar, OpenPrayer, OpenSettings, RepeatRule, Schedule };
enum Command { CompleteCommand = 401, StarCommand, EditCommand, DeleteCommand, FocusCommand };
enum SettingsCommand { ToggleNotch = 501, ToggleNotchPrayer, ToggleStartup, BackupCommand, ImportCommand, ExportCommand,
                       OpenDataFolder, QuickCapture, OpenWindow, ExitWindow, FeatureFocus, FeatureAppearance, FeatureSettings, FeatureUndo, FeatureShortcut, ShowFeatures, ListBase = 560, AppearanceBase = 540, ShortcutBase = 520 };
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
    bool dueVisible=false,hotkeyRegistered=false,startHidden=false,notchAnswer=false;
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
    HWND reminderLabel = nullptr, reminder = nullptr;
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
    int countY=200,dateWidth=190,timeX=0,footer=56;
    static constexpr int railHeight=118;
    std::vector<Task> cache;
    TaskId editingId = 0;
    bool refreshing = false, failed = false;
    HoverFade fades;
    HWND scheduleButton = nullptr, tooltip = nullptr;
    std::wstring tooltipText;
    bool scheduleOpen = false, restoreMaximized = false, layingOut = false;
    // List motion. The native list keeps selection, scrolling and accessibility; only drawing is eased.
    double scrollY = 0, scrollFrom = 0, scrollTarget = 0, scrollStart = 0, glideStart = 0;
    std::map<TaskId, double> glide; // distance from the old position
    std::vector<TaskId> appearing;
    TaskId hotTask = 0;
    int hotZone = 0;
    double hotValue = 0;
    std::wstring status = L"All changes saved on this device.";
    Impl(SqliteRepository& tasks, std::wstring directory, std::unique_ptr<CalendarGateway> gateway, AppOptions appOptions)
        : repository(tasks), service(tasks), calendarSync(tasks,std::move(gateway)), calendarWindow(calendarSync), options(appOptions),
          googleClock(appOptions.synchronizeClock), localCalendar(googleClock), prayers(googleClock,directory), settings(directory),
          calendarRepository(tasks), dataDirectory(std::move(directory)) { appearance()=settings.appearance; palette.update(); }
    ~Impl() {
        for (const void* owner : {static_cast<const void*>(&scrollY), static_cast<const void*>(&glide), static_cast<const void*>(&hotTask)}) Motion::shared().stop(owner);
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
        for (HWND control : {input, search, list, taskLists, about, stopwatchButton, calendarButton, localCalendarButton, prayerButton, powerButton, settingsButton, repeat, add, cancel, undo, edit, star, remove, complete, previousPage, nextPage, dueDate, dueTime, reminder, scheduleButton})
            if (control) SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(normal), TRUE);
        for (HWND control : {searchLabel, inputLabel, statusText, pageText, dueDateLabel, dueTimeLabel, reminderLabel, repeatLabel}) if (control) SendMessageW(control,WM_SETFONT,reinterpret_cast<WPARAM>(smallFont),TRUE);
        for(HWND combo:{reminder,repeat})if(combo) { SendMessageW(combo,CB_SETITEMHEIGHT,static_cast<WPARAM>(-1),px(34)); SendMessageW(combo,CB_SETITEMHEIGHT,0,px(34)); }
        if(taskListsLabel) SendMessageW(taskListsLabel,WM_SETFONT,reinterpret_cast<WPARAM>(bold),TRUE);
        // Keep the native popup width tied to the field as the layout and DPI change.
        if(taskLists) { SendMessageW(taskLists,CB_SETITEMHEIGHT,static_cast<WPARAM>(-1),px(38)); SendMessageW(taskLists,CB_SETITEMHEIGHT,0,px(38)); }
        if (list) {
            HIMAGELIST next = ImageList_Create(1, px(64), ILC_COLOR32, 1, 0);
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
        scheduleButton=button(L"Schedule",Schedule);add=button(L"Add task",Add); cancel=button(L"Cancel",Cancel); undo=button(L"Undo",Undo);
        auto fieldLabel=[&](const wchar_t* text) { return CreateWindowExW(0,L"STATIC",text,WS_CHILD|WS_VISIBLE,0,0,0,0,window,nullptr,nullptr,nullptr); };
        dueDateLabel=fieldLabel(L"Date");
        dueDate=CreateWindowExW(0,DATETIMEPICK_CLASSW,L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|DTS_SHORTDATEFORMAT,0,0,0,0,window,reinterpret_cast<HMENU>(DueDate),nullptr,nullptr);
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
        ListView_SetExtendedListViewStyle(list,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER);
        ListView_SetBkColor(list,palette.canvas); ListView_SetTextBkColor(list,palette.canvas); ListView_SetTextColor(list,palette.text);
        LVCOLUMNW column{}; column.mask=LVCF_WIDTH|LVCF_TEXT; column.cx=px(600); column.pszText=const_cast<wchar_t*>(L"Task"); ListView_InsertColumn(list,0,&column);
        complete=button(L"Complete",Complete); edit=button(L"Edit",Edit); star=button(L"Mark important",Star); remove=button(L"Delete",Remove);
        statusText=CreateWindowExW(0,L"STATIC",status.c_str(),WS_CHILD|WS_VISIBLE|SS_LEFT|SS_CENTERIMAGE|SS_ENDELLIPSIS,
            0,0,0,0,window,nullptr,nullptr,nullptr);
        previousPage=button(L"Previous",PreviousPage); nextPage=button(L"Next",NextPage);
        pageText=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|WS_VISIBLE|SS_CENTER|SS_CENTERIMAGE,
            0,0,0,0,window,nullptr,nullptr,nullptr);
        surfaceBrush=CreateSolidBrush(palette.surface); canvasBrush=CreateSolidBrush(palette.canvas); railBrush=CreateSolidBrush(palette.rail); createFonts();
        applyControlTheme();
        tooltip=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_NOPREFIX|TTS_ALWAYSTIP,0,0,0,0,window,nullptr,nullptr,nullptr);
        for(HWND tool:{stopwatchButton,localCalendarButton,prayerButton,calendarButton,powerButton,settingsButton,about,scheduleButton,add}) {
            TOOLINFOW info{};info.cbSize=sizeof(info);info.uFlags=TTF_IDISHWND|TTF_SUBCLASS;info.hwnd=window;
            info.uId=reinterpret_cast<UINT_PTR>(tool);info.lpszText=LPSTR_TEXTCALLBACKW;SendMessageW(tooltip,TTM_ADDTOOLW,0,reinterpret_cast<LPARAM>(&info));
        }
        viewport.attach(window,[this]{layout();});
        ShowWindow(cancel,SW_HIDE); refresh(false); SetFocus(input);
    }
    void place(HWND control, int x, int y, int w, int h) { viewport.place(control,x,y,w,h); }
    int searchWidthForLayout() const { return stackedSearch?rightEdge-mainX:std::min(260,(rightEdge-mainX)/2-15); }
    void applyControlTheme() {
        themeMenus(palette);themeScroll(list,palette);
        // Preserve native date editing, calendar geometry and system accessibility.
        for(HWND combo:{reminder,repeat,taskLists}) {
            SetWindowTheme(combo,L"",L"");
            COMBOBOXINFO info{};info.cbSize=sizeof(info);
            if(GetComboBoxInfo(combo,&info)&&info.hwndList)SetWindowTheme(info.hwndList,L"",L"");
        }
    }
    static LRESULT CALLBACK controlProcedure(HWND hwnd,UINT message,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data) {
        auto self=reinterpret_cast<Impl*>(data);
        if(message==WM_MOUSEMOVE&&!GetPropW(hwnd,L"Perch.Hover")) {
            SetPropW(hwnd,L"Perch.Hover",reinterpret_cast<HANDLE>(1));
            TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};TrackMouseEvent(&track);self->fades.set(hwnd,true);
        }
        if(message==WM_MOUSELEAVE){RemovePropW(hwnd,L"Perch.Hover");self->fades.set(hwnd,false);}
        if(message==WM_ERASEBKGND)return 1;
        if(message==WM_SETFOCUS||message==WM_KILLFOCUS||message==WM_ENABLE) {
            InvalidateRect(self->window,nullptr,FALSE);InvalidateRect(hwnd,nullptr,FALSE);
        }
        if(message==WM_NCDESTROY){RemovePropW(hwnd,L"Perch.Hover");RemoveWindowSubclass(hwnd,controlProcedure,1);}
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
            PAINTSTRUCT state{};HDC target=BeginPaint(hwnd,&state);RECT r{};GetClientRect(hwnd,&r);
            {Buffered buffer(target,r);HDC dc=buffer.dc();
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
            if(focus){RECT ring=r;InflateRect(&ring,-self->px(4),-self->px(4));DrawFocusRect(dc,&ring);}}
            EndPaint(hwnd,&state);return 0;
        }
        if(message==WM_ERASEBKGND)return 1;
        if(message==WM_SETFOCUS||message==WM_KILLFOCUS||message==WM_ENABLE)InvalidateRect(hwnd,nullptr,FALSE);
        if(message==WM_NCDESTROY)RemoveWindowSubclass(hwnd,comboProcedure,1);
        return DefSubclassProc(hwnd,message,w,l);
    }
    void layout() {
        if(layingOut)return;
        layingOut=true;
        // Showing or hiding the scroll bar changes the width once; lay out again for the new width.
        for(int pass=0;pass<3;++pass) {
            RECT before{},after{};GetClientRect(window,&before);arrange();GetClientRect(window,&after);
            if(before.right==after.right)break;
        }
        layingOut=false;
        InvalidateRect(window,nullptr,FALSE);
    }
    void arrange() {
        RECT client{};GetClientRect(window,&client);width=MulDiv(client.right,96,dpi);
        compact=width<760;rail=width<870?188:218;
        mainX=compact?24:rail+36;rightEdge=width-(compact?24:36);
        int content=rightEdge-mainX;
        stackedSearch=stackedActions=content<560;stackedSchedule=content<520;bool wideSchedule=content>=700;
        headerY=compact?railHeight+20:30;
        searchY=stackedSearch?headerY+56:headerY+8;
        composerY=stackedSearch?searchY+54:headerY+92;
        dateY=composerY+66;
        reminderY=dateY+(stackedSchedule?64:0);
        repeatY=wideSchedule||stackedSchedule?reminderY:reminderY+64;
        countY=scheduleOpen?repeatY+70:composerY+68;
        listTop=countY+(stackedActions?74:40);
        bool paged=total>pageSize;
        footer=paged&&stackedActions?92:56;
        height=viewport.begin(window,dpi,std::max(compact?0:580,listTop+150+footer));
        if(compact) {
            place(taskListsLabel,198,14,1,1);place(taskLists,200,17,width-224,190);
            int slot=(width-48)/7,index=0;
            for(HWND tool:{stopwatchButton,localCalendarButton,prayerButton,calendarButton,powerButton,settingsButton,about})
                place(tool,24+slot*index++,66,slot-4,40);
        } else {
            place(taskListsLabel,28,133,rail-48,22);place(taskLists,16,160,rail-32,190);
            int toolY=222;
            for(HWND tool:{stopwatchButton,localCalendarButton,prayerButton,calendarButton,powerButton}) {
                place(tool,12,toolY,rail-24,44);toolY+=48;
            }
            place(settingsButton,12,height-108,rail-24,44);place(about,12,height-58,rail-24,40);
        }
        int searchWidth=searchWidthForLayout(),searchX=rightEdge-searchWidth;
        place(searchLabel,searchX-2,searchY,1,1);place(search,searchX+38,searchY+10,searchWidth-54,22);
        place(inputLabel,mainX-2,composerY,1,1);
        bool roomy=content>=560;
        int addWidth=editingId?82:roomy?112:44,scheduleWidth=roomy?scheduleTextWidth()+50:44,cancelWidth=editingId?76:0;
        int addX=rightEdge-7-cancelWidth-addWidth,scheduleX=addX-6-scheduleWidth;
        place(input,mainX+18,composerY+15,scheduleX-mainX-24,24);
        place(scheduleButton,scheduleX,composerY+7,scheduleWidth,40);
        place(add,addX,composerY+7,addWidth,40);
        place(cancel,rightEdge-77,composerY+7,70,40);ShowWindow(cancel,editingId?SW_SHOW:SW_HIDE);
        dateWidth=stackedSchedule?content-132:std::min(190,content-322);timeX=mainX+dateWidth+12;
        int reminderX=stackedSchedule?mainX:timeX+132;
        place(dueDateLabel,mainX,dateY,dateWidth,18);place(dueDate,mainX+8,dateY+27,dateWidth-16,24);
        place(dueTimeLabel,timeX,dateY,120,18);place(dueTime,timeX+8,dateY+27,104,24);
        int choiceWidth=wideSchedule||stackedSchedule?(rightEdge-reminderX-12)/2:rightEdge-reminderX;
        int repeatX=wideSchedule||stackedSchedule?reminderX+choiceWidth+12:mainX,repeatWidth=wideSchedule||stackedSchedule?choiceWidth:dateWidth;
        place(reminderLabel,reminderX,reminderY,choiceWidth,18);place(reminder,reminderX,reminderY+21,choiceWidth,250);
        place(repeatLabel,repeatX,repeatY,repeatWidth,18);place(repeat,repeatX,repeatY+21,repeatWidth,250);
        for(HWND control:{dueDateLabel,dueDate,dueTimeLabel,dueTime,reminderLabel,reminder,repeatLabel,repeat})ShowWindow(control,scheduleOpen?SW_SHOW:SW_HIDE);
        place(list,mainX,listTop,content,height-listTop-footer);
        int column=std::max(px(100),px(content)-GetSystemMetrics(SM_CXVSCROLL)-2);
        if(ListView_GetColumnWidth(list,0)!=column)ListView_SetColumnWidth(list,0,column);
        // Actions share the count's line, so selecting a task never moves the list.
        int actionY=countY+(stackedActions?34:0),x=stackedActions?mainX:rightEdge-358;
        place(complete,x,actionY,88,32);place(edit,x+94,actionY,60,32);place(star,x+160,actionY,128,32);place(remove,x+294,actionY,64,32);
        place(undo,rightEdge-84,height-43,84,32);
        int pageY=stackedActions?height-80:height-43,pageX=stackedActions?mainX:rightEdge-84-246;
        place(previousPage,pageX,pageY,84,32);place(pageText,pageX+88,pageY,76,32);place(nextPage,pageX+168,pageY,66,32);
        place(statusText,mainX,height-42,(paged&&!stackedActions?pageX:rightEdge-92)-mainX-8,30);
        if(scrollTarget!=nativeScroll())snapScroll();
        InvalidateRect(list,nullptr,FALSE);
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
    static void setText(HWND control,const std::wstring& text) {if(windowText(control)!=text)SetWindowTextW(control,text.c_str());}
    void updateActions() {
        int index=ListView_GetNextItem(list,-1,LVNI_SELECTED);
        Task* task=taskAt(index);
        bool selected=task!=nullptr;
        HWND focused=GetFocus();
        for(HWND action:{complete,edit,star,remove}) {
            bool visible=(GetWindowLongPtrW(action,GWL_STYLE)&WS_VISIBLE)!=0;
            if(visible==selected)continue;
            if(focused==action)SetFocus(list);
            ShowWindow(action,selected?SW_SHOWNA:SW_HIDE);
        }
        bool canUndo=service.canUndo();
        if((IsWindowEnabled(undo)!=FALSE)!=canUndo){if(focused==undo)SetFocus(list);EnableWindow(undo,canUndo);}
        setText(complete,task&&task->completed?L"Reopen":L"Complete");
        setText(star,task&&task->starred?L"Unmark important":L"Mark important");
    }
    // Follow the selected task by ID. After completing or deleting a row here, stay on
    // the same row so the next task is ready.
    void refresh(bool keepSelection = true, bool byRow = false) {
        TaskId followed=keepSelection&&!byRow?selectedId():0;
        int selection=keepSelection?ListView_GetNextItem(list,-1,LVNI_SELECTED):-1;
        refreshing=true;
        auto before=visibleRows();bool wasPaged=total>pageSize,wasEmpty=total==0;
        try {
            query.dayEnd=localDayEnd(currentTime());
            Counts nextCounts=repository.counts(query.dayEnd); int nextTotal=repository.count(query);
            int nextOffset=nextTotal>0?std::min(offset,((nextTotal-1)/pageSize)*pageSize):0;
            auto nextRows=nextTotal>0?repository.page(query,nextOffset,pageSize):std::vector<Task>{};
            counts=nextCounts; total=nextTotal; offset=nextOffset; cache=std::move(nextRows);
            int visibleCount=static_cast<int>(cache.size());
            if(followed) for(int i=0;i<visibleCount;++i) if(cache[i].id==followed) selection=i;
            SendMessageW(list,WM_SETREDRAW,FALSE,0);
            ListView_SetItemCountEx(list,visibleCount,LVSICF_NOSCROLL);
            ListView_SetItemState(list,-1,0,LVIS_SELECTED|LVIS_FOCUSED);
            if (selection>=0 && visibleCount>0) ListView_SetItemState(list,std::min(selection,visibleCount-1),LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
            SendMessageW(list,WM_SETREDRAW,TRUE,0);
            bool paged=total>pageSize;
            for(HWND control:{previousPage,nextPage,pageText})ShowWindow(control,paged?SW_SHOWNA:SW_HIDE);
            if(paged!=wasPaged)layout();
            EnableWindow(previousPage,offset>0); EnableWindow(nextPage,offset+pageSize<total);
            std::wstring pageName=dayapp::number(offset/pageSize+1)+L" / "+dayapp::number((total+pageSize-1)/pageSize);
            setText(pageText,pageName);
            setText(list,total?L"Tasks":query.search.empty()?L"Tasks: no tasks in this view":L"Tasks: no matching tasks");
            updateTaskLists();
            refreshing=false; updateActions();
            snapScroll();startGlide(before,keepSelection&&!wasEmpty);
            InvalidateRect(list,nullptr,FALSE);
            RECT heading=rect(mainX,headerY-viewport.offset(),rightEdge-mainX,countY-headerY+34);InvalidateRect(window,&heading,FALSE);
            calendarStatuses.clear();
            if(!calendarRepository.calendarConnection().subject.empty())
                for(const auto& task:cache)calendarStatuses.push_back(calendarRepository.calendarTaskStatus(task.id));
            calendarWindow.update();
            armReminder();
            tasksChanged();
        } catch (...) { refreshing=false; SendMessageW(list,WM_SETREDRAW,TRUE,0); throw; }
    }
    // List motion --------------------------------------------------------------------------
    double pitch() const {
        RECT r{};return total&&ListView_GetItemRect(list,0,&r,LVIR_BOUNDS)&&r.bottom>r.top?r.bottom-r.top:px(64);
    }
    double nativeScroll() const {return total?ListView_GetTopIndex(list)*pitch():0;}
    void snapScroll() {Motion::shared().stop(&scrollY);scrollY=scrollTarget=nativeScroll();}
    void followScroll() {
        double target=nativeScroll();if(target==scrollTarget)return;
        if(!motionEnabled()||!IsWindowVisible(list)){snapScroll();InvalidateRect(list,nullptr,FALSE);return;}
        RECT r{};GetClientRect(list,&r);
        // Long jumps start one screen away, so they stay quick and readable.
        scrollFrom=std::max(target-r.bottom,std::min(target+r.bottom,scrollY));scrollTarget=target;scrollStart=motionTime()-16;
        auto step=[this]{
            double t=(motionTime()-scrollStart)/220;
            scrollY=t<1?scrollFrom+(scrollTarget-scrollFrom)*easeOut(t):scrollTarget;
            InvalidateRect(list,nullptr,FALSE);UpdateWindow(list);return t<1;
        };
        if(step())Motion::shared().run(&scrollY,step); // the first frame answers the wheel at once
    }
    std::map<TaskId,double> visibleRows() {
        std::map<TaskId,double> rows;
        if(!list||!IsWindowVisible(list)||cache.empty())return rows;
        RECT r{};GetClientRect(list,&r);double step=pitch();
        for(int i=std::max(0,static_cast<int>(scrollY/step));i<static_cast<int>(cache.size())&&i*step-scrollY<r.bottom;++i)rows[cache[i].id]=i*step-scrollY;
        return rows;
    }
    // Rows travel from where they were. New ones fade in.
    void startGlide(const std::map<TaskId,double>& before,bool sameList) {
        Motion::shared().stop(&glide);glide.clear();appearing.clear();
        if(!motionEnabled()||!IsWindowVisible(list))return;
        for(const auto& row:visibleRows()) {
            auto old=before.find(row.first);
            if(old==before.end())appearing.push_back(row.first);
            else if(sameList&&std::abs(old->second-row.second)>=1)glide[row.first]=old->second-row.second;
        }
        if(glide.empty()&&appearing.empty())return;
        glideStart=motionTime();
        Motion::shared().run(&glide,[this]{
            bool more=motionTime()-glideStart<240;if(!more){glide.clear();appearing.clear();}
            InvalidateRect(list,nullptr,FALSE);UpdateWindow(list);return more;
        });
    }
    void setHot(TaskId task,int zone) {
        if(task==hotTask&&zone==hotZone)return;
        bool changed=task!=hotTask;hotTask=task;hotZone=zone;
        if(changed) {
            Motion::shared().stop(&hotTask);hotValue=motionEnabled()?0:1;
            double start=motionTime();
            if(task&&hotValue<1)Motion::shared().run(&hotTask,[this,start]{
                hotValue=std::min(1.,(motionTime()-start)/120);InvalidateRect(list,nullptr,FALSE);return hotValue<1;});
        }
        InvalidateRect(list,nullptr,FALSE);
    }
    // From the left: 1 check, 2 title, 3 edit, 4 delete, 5 star.
    int zoneAt(int x) const {
        RECT r{};GetClientRect(list,&r);
        return x<px(50)?1:x>=r.right-px(46)?5:x>=r.right-px(82)?4:x>=r.right-px(118)?3:2;
    }
    void hover(POINT point) {
        LVHITTESTINFO hit{};hit.pt=point;
        Task* task=total?taskAt(ListView_HitTest(list,&hit)):nullptr;
        setHot(task?task->id:0,task?zoneAt(point.x):0);
        TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,list,0};TrackMouseEvent(&track);
    }
    void paintList(HDC dc) {
        if(!total){drawEmpty(dc);return;}
        RECT client{};GetClientRect(list,&client);fill(dc,client,palette.canvas);
        double step=pitch(),remaining=1-easeOut((motionTime()-glideStart)/240);
        int count=static_cast<int>(cache.size());
        for(int i=std::max(0,static_cast<int>(scrollY/step)-1);i<count&&i*step-scrollY<client.bottom+step;++i) {
            double y=i*step-scrollY;auto moving=glide.find(cache[i].id);
            if(moving!=glide.end())y+=moving->second*remaining;
            RECT r{0,static_cast<LONG>(std::lround(y)),client.right,static_cast<LONG>(std::lround(y+step))};
            if(r.bottom<=0||r.top>=client.bottom)continue;
            if(std::find(appearing.begin(),appearing.end(),cache[i].id)==appearing.end()){drawRow(dc,i,r);continue;}
            RECT local{0,0,r.right,r.bottom-r.top};
            HDC layer=CreateCompatibleDC(dc);HBITMAP bitmap=CreateCompatibleBitmap(dc,local.right,local.bottom);auto old=SelectObject(layer,bitmap);
            fill(layer,local,palette.canvas);drawRow(layer,i,local);
            BLENDFUNCTION mix{AC_SRC_OVER,0,static_cast<BYTE>(255*(1-remaining)),0};
            GdiAlphaBlend(dc,0,r.top,local.right,local.bottom,layer,0,0,local.right,local.bottom,mix);
            SelectObject(layer,old);DeleteObject(bitmap);DeleteDC(layer);
        }
    }
    void notice(const std::wstring& message, bool error=false) {
        status=message; failed=error;
        if (statusText) {
            setText(statusText,status);
            InvalidateRect(statusText,nullptr,TRUE);
            NotifyWinEvent(EVENT_OBJECT_NAMECHANGE,statusText,OBJID_CLIENT,CHILDID_SELF);
        }
    }
    void report(const std::exception& error) {
        std::wstring text;
        try { text=fromUtf8(error.what()); } catch (...) { text=L"Something went wrong. Please try again."; }
        notice(text,true);
        if (window && list) updateActions();
    }
    bool chosenDate(SYSTEMTIME& date) const {return scheduleOpen&&DateTime_GetSystemtime(dueDate,&date)==GDT_VALID;}
    void updateScheduleControls() {
        SYSTEMTIME date{};
        bool scheduled=dueDate&&chosenDate(date);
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
        scheduleOpen=false;DateTime_SetSystemtime(dueDate,GDT_VALID,&local);DateTime_SetSystemtime(dueTime,GDT_VALID,&local);
        SendMessageW(reminder,CB_SETCURSEL,0,0);SendMessageW(repeat,CB_SETCURSEL,0,0);
        updateScheduleControls();
    }
    std::wstring scheduleText() const {
        SYSTEMTIME date{},time{};
        if(!chosenDate(date)||DateTime_GetSystemtime(dueTime,&time)!=GDT_VALID)return L"Schedule";
        date.wHour=time.wHour;date.wMinute=time.wMinute;date.wSecond=time.wSecond;
        try {return friendlyTaskTime(taskTimeFromLocal(date),currentTime());}catch(const std::exception&){return L"Schedule";}
    }
    int scheduleTextWidth() const {
        HDC dc=GetDC(window);auto old=SelectObject(dc,smallFont);SIZE size{};auto text=windowText(scheduleButton);
        GetTextExtentPoint32W(dc,text.c_str(),static_cast<int>(text.size()),&size);SelectObject(dc,old);ReleaseDC(window,dc);
        return MulDiv(size.cx,96,dpi)+2;
    }
    void updateScheduleText() {
        auto text=scheduleText();if(windowText(scheduleButton)==text)return;
        SetWindowTextW(scheduleButton,text.c_str());layout();
    }
    // Opening the row suggests the next full hour. Closing it removes the time.
    void toggleSchedule() {
        scheduleOpen=!scheduleOpen;
        if(scheduleOpen) {
            SYSTEMTIME local=localTaskTime((currentTime()/3600+1)*3600);
            DateTime_SetSystemtime(dueDate,GDT_VALID,&local);DateTime_SetSystemtime(dueTime,GDT_VALID,&local);updateScheduleControls();
        } else resetSchedule();
        setText(scheduleButton,scheduleText());layout();SetFocus(scheduleOpen?dueDate:input);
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
    std::vector<Task> notchTasks(Filter filter,int from,int limit) override {
        Query wanted;wanted.filter=filter;wanted.dayEnd=query.dayEnd;
        auto tasks=repository.page(wanted,from,limit);
        if(filter==Filter::All)tasks.erase(std::remove_if(tasks.begin(),tasks.end(),[](const Task& t){return t.completed;}),tasks.end());
        return tasks;
    }
    std::vector<Task> notchFind(const std::wstring& text,int limit) override {
        Query wanted;wanted.search=text;return repository.page(wanted,0,limit);
    }
    // The notch shows this list as tiles and searches it. Add new features here.
    std::vector<NotchFeature> notchFeatures() override {
        // A tile label puts the feature on the first screen; the others are found by searching.
        auto entry=[](int id,Icon icon,const wchar_t* name,const wchar_t* words,std::wstring state=L"",const wchar_t* tile=L"",bool stays=false) {
            NotchFeature f;f.id=id;f.icon=static_cast<int>(icon);f.name=name;f.words=words;f.state=std::move(state);f.tile=tile;f.stays=stays;return f;
        };
        auto onOff=[](bool on){return std::wstring(on?L"On":L"Off");};
        static const wchar_t* looks[]={L"Same as Windows",L"Light",L"Dark"};
        const std::wstring current=L"Current";
        return {
            entry(ListBase+1,Icon::List,L"Today & overdue",L"today due tasks list اليوم",dayapp::number(counts.today),L"Today",true),
            entry(FeatureFocus,Icon::Focus,L"Focus session",L"pomodoro timer break concentrate تركيز مؤقت",focusTimer.active()?L"Running":L"",L"Focus",true),
            entry(OpenStopwatch,Icon::Stopwatch,L"Stopwatch",L"timer laps time ساعة ايقاف",stopwatch.running()?L"Running":L"",L"Stopwatch"),
            entry(OpenLocalCalendar,Icon::Calendar,L"Calendar",L"hijri gregorian month date clock تقويم هجري ميلادي تاريخ",L"",L"Calendar"),
            entry(OpenPrayer,Icon::Moon,L"Prayer times",L"adhan azan city salah صلاة الصلاة اذان مواقيت",prayers.summary(),L"Prayer"),
            entry(OpenPower,Icon::Power,L"Power schedule",L"shut down shutdown restart computer off اغلاق ايقاف الجهاز",powerWindow.scheduled()?L"Scheduled":L"",L"Power"),
            entry(OpenCalendar,Icon::Sync,L"Google Calendar",L"sync publish connect account جوجل مزامنة",L"",L"Google"),
            entry(OpenWindow,Icon::Window,L"Open workspace",L"perch window tasks manage full نافذة المهام",L"",L"Workspace"),
            entry(FeatureAppearance,Icon::Theme,L"Theme",L"appearance mode colors مظهر",looks[settings.appearance],L"Theme",true),
            entry(BackupCommand,Icon::Save,L"Back up tasks",L"backup save copy database نسخة احتياطية",L"",L"Back up"),
            entry(FeatureSettings,Icon::Settings,L"Settings & data",L"options preferences اعدادات",L"",L"Settings",true),
            entry(About,Icon::Info,L"About & shortcuts",L"help keyboard version مساعدة",L"",L"About"),
            entry(QuickCapture,Icon::Plus,L"Add a task",L"new create quick capture اضافة مهمة جديدة",L"",L"",true),
            entry(ListBase,Icon::List,L"All tasks",L"list everything open كل المهام",dayapp::number(counts.active),L"",true),
            entry(ListBase+2,Icon::Calendar,L"Upcoming tasks",L"later next scheduled list قادمة",dayapp::number(counts.upcoming),L"",true),
            entry(ListBase+3,Icon::Star,L"Important tasks",L"starred favorite list مهمة",dayapp::number(counts.important),L"",true),
            entry(ListBase+4,Icon::Check,L"Completed tasks",L"done finished reopen list مكتملة",dayapp::number(counts.completed),L"",true),
            entry(FeatureUndo,Icon::Undo,L"Undo last change",L"revert restore تراجع",service.canUndo()?L"":L"Nothing to undo",L"",true),
            entry(ImportCommand,Icon::Folder,L"Import tasks",L"restore backup tandone load استيراد"),
            entry(ExportCommand,Icon::Table,L"Export to a spreadsheet",L"csv excel save tasks تصدير"),
            entry(OpenDataFolder,Icon::Folder,L"Open data folder",L"files backups location مجلد"),
            entry(AppearanceBase+2,Icon::Theme,L"Dark theme",L"night mode appearance داكن",settings.appearance==2?current:L"",L"",true),
            entry(AppearanceBase+1,Icon::Theme,L"Light theme",L"day mode appearance فاتح",settings.appearance==1?current:L"",L"",true),
            entry(AppearanceBase,Icon::Theme,L"Match Windows theme",L"system automatic mode appearance",settings.appearance==0?current:L"",L"",true),
            entry(FeatureShortcut,Icon::Keyboard,L"Quick capture shortcut",L"hotkey global keyboard اختصار",captureShortcuts()[settings.shortcut].name,L"",true),
            entry(ToggleNotchPrayer,Icon::Moon,L"Next prayer in the notch",L"show times صلاة",onOff(settings.notchPrayer),L"",true),
            entry(ToggleStartup,Icon::Window,L"Start with Windows",L"startup sign in boot login تشغيل",options.installed?onOff(startup.enabled(currentExecutable())):L"Not for portable copies",L"",true),
            entry(ToggleNotch,Icon::Close,settings.notch?L"Hide the notch":L"Keep the notch visible",L"show notch turn off اخفاء"),
            entry(ExitWindow,Icon::Exit,L"Exit Perch",L"quit close stop خروج")};
    }
    void notchRun(int id,POINT menuAt) override {
        auto before=status;status.clear();notchAnswer=true;
        try {
            if(id>=ListBase&&id<ListBase+taskListCount)notch.showList(taskListFilters[id-ListBase],window);
            else switch(id) {
            case FeatureFocus:if(focusTimer.active())notch.showFocus();else notch.focusSetup(0,L"",window);break;
            case FeatureAppearance:
                settingsCommand(chooseFrom({L"Use Windows setting",L"Light",L"Dark"},AppearanceBase,settings.appearance,menuAt));break;
            case FeatureShortcut: {
                std::vector<std::wstring> names;
                for(int i=0;i<captureShortcutCount;++i)names.push_back(captureShortcuts()[i].name);
                settingsCommand(chooseFrom(names,ShortcutBase,settings.shortcut,menuAt));break;}
            case FeatureSettings:settingsMenu(menuAt,true,notch.handle());break;
            case FeatureUndo:if(service.canUndo())undoLast();break;
            case ToggleStartup:if(options.installed)settingsCommand(id);break;
            case About:case OpenStopwatch:case OpenCalendar:case OpenPower:case OpenLocalCalendar:case OpenPrayer:command(id);break;
            default:settingsCommand(id);
            }
        } catch(const std::exception& error) {report(error);}
        notchAnswer=false;
        // The workspace status line may be out of sight, so say what happened on a card.
        if(!status.empty()&&IsWindow(window)&&GetForegroundWindow()!=window) {
            Card card;card.key=L"answer";card.heading=failed?L"That didn't work":L"Perch";card.title=status;
            card.actions={L"OK"};card.expiresAt=GetTickCount64()+(failed?30000:8000);
            cards.close(L"answer");cards.show(std::move(card));
        }
        if(status.empty())status=before;
    }
    int chooseFrom(const std::vector<std::wstring>& names,int base,int current,POINT at) {
        HMENU menu=CreatePopupMenu();if(!menu)return 0;
        for(int i=0;i<static_cast<int>(names.size());++i)AppendMenuW(menu,MF_STRING|(current==i?MF_CHECKED:0),base+i,names[i].c_str());
        int choice=TrackPopupMenu(menu,TPM_RETURNCMD,at.x,at.y,0,notch.handle(),nullptr);DestroyMenu(menu);
        return choice;
    }
    void notchDelete(TaskId id) override {service.remove(id);if(editingId==id)cancelEdit();afterNotchChange(L"Task deleted. Undo is here if you need it.");}
    void notchEdit(TaskId id) override {restoreFromTray();reveal(id);startEdit();}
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
        resetSchedule();setText(scheduleButton,L"Schedule");
        SendMessageW(input,EM_SETCUEBANNER,TRUE,reinterpret_cast<LPARAM>(L"What would you like to get done?")); layout();
    }
    void save() {
        std::wstring value=windowText(input);
        bool wasEditing=editingId!=0;
        SYSTEMTIME date{}, time{}; std::int64_t dueAt=0; int minutes=-1,rule=RepeatNone;
        if (chosenDate(date)) {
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
            scheduleOpen=true;
            DateTime_SetSystemtime(dueDate,GDT_VALID,&local); DateTime_SetSystemtime(dueTime,GDT_VALID,&local);
            for (int i=0;i<7;++i) if(reminderOffsets[i]==task.reminderMinutes) SendMessageW(reminder,CB_SETCURSEL,i,0);
            SendMessageW(repeat,CB_SETCURSEL,task.repeat,0);
            updateScheduleControls();
        }
        scheduleOpen=task.dueAt!=0;setText(scheduleButton,scheduleText());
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
        std::wstring text=L"Perch 1.2\nA quiet place for what's next.\n\n"
            L"Ctrl+N  Add a task\nCtrl+K  Find any feature, setting or task in the notch\nCtrl+Shift+N  Quick capture in the notch\nCtrl+F  Search\nF2  Edit the selected task\nSpace  Complete or reopen\nCtrl+S  Mark or unmark important\nDelete  Delete the selected task\nCtrl+Z  Undo the last task change (outside text fields)\nEscape  Cancel editing or clear search\n\n"
            L"Ctrl+Left / Ctrl+Right  Previous / next task page\nCtrl+Shift+T  Open stopwatch\nCtrl+Shift+R  Go to the first reminder card\n\n"
            L"Quick capture understands phrases such as \"Meeting tomorrow at 3pm #important\" in English and Arabic. Nothing is saved until you accept it.\n\n"
            L"Closing the window keeps reminders, focus and the notch running. Choose Exit from the tray icon to stop Perch.\nUse Settings & data for the notch, the global shortcut, Start with Windows, backups and import.\n\n"
            L"Your tasks are saved offline in:\n"+dataDirectory+L"\n\nGoogle Calendar is optional; connect it from the sidebar.\nNo account is needed for local tasks. No tracking.";
        ui::showMessage(window,L"About Perch",L"About & shortcuts",text);
    }
    void command(int id) {
        switch(id) {
        case Add:save();break;
        case Schedule:toggleSchedule();break;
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
            bool useCurrentTime=!chosenDate(initial);
            if(useCurrentTime)GetLocalTime(&initial);
            else if(DateTime_GetSystemtime(dueTime,&time)==GDT_VALID){initial.wHour=time.wHour;initial.wMinute=time.wMinute;initial.wSecond=time.wSecond;}
            bool fromNotch=notchAnswer;
            localCalendar.show(window,initial,[this,fromNotch](SYSTEMTIME value){
                if(fromNotch) {
                    // Opened from the notch: the chosen time joins the draft there.
                    value.wMilliseconds=0;auto text=formattedLocalTime(value);
                    std::wstring words;for(wchar_t c:text)if(c!=L' '||(!words.empty()&&words.back()!=L' '))words+=c;
                    notch.captureText(words,window);return;
                }
                DateTime_SetSystemtime(dueDate,GDT_VALID,&value);DateTime_SetSystemtime(dueTime,GDT_VALID,&value);
                scheduleOpen=true;updateScheduleControls();setText(scheduleButton,scheduleText());layout();notice(L"Date and exact time selected. Add or save the task to keep them.");
                SetForegroundWindow(window);SetFocus(input);
            },useCurrentTime);break;}
        case OpenPower:powerWindow.show(window);break;
        case OpenSettings:{RECT r{};GetWindowRect(settingsButton,&r);settingsMenu({r.left,r.top},false);break;}
        case FocusCommand:{Task* task=taskAt(ListView_GetNextItem(list,-1,LVNI_SELECTED));if(task)startFocusFor(*task);break;}
        }
    }
    void drawButton(const DRAWITEMSTRUCT& item) {
        Buffered buffer(item.hDC,item.rcItem);HDC dc=buffer.dc();
        int id=static_cast<int>(item.CtlID); RECT r=item.rcItem;
        bool disabled=(item.itemState&ODS_DISABLED)!=0, pressed=(item.itemState&ODS_SELECTED)!=0;
        double hot=disabled?0:fades.value(item.hwndItem);
        bool onRail=id==About||id==OpenStopwatch||id==OpenCalendar||id==OpenLocalCalendar||id==OpenPower||id==OpenPrayer||id==OpenSettings;
        bool inComposer=id==Add||id==Schedule||id==Cancel;
        COLORREF behind=onRail?palette.rail:inComposer?palette.surface:palette.canvas;
        COLORREF foreground=onRail?palette.railText:palette.text,background=behind;
        fill(dc,r,behind);
        if(id==Add) {
            background=pressed?palette.accentPressed:blend(palette.accent,palette.accentHover,hot);foreground=palette.accentText;
        } else {
            COLORREF target=onRail?palette.railSelected:palette.hover;
            background=pressed?(onRail?blend(target,palette.railText,.12):palette.selected):blend(behind,target,hot);
            if(palette.highContrast&&(pressed||hot>.5))foreground=palette.accentText;
            if(id==Schedule&&scheduleOpen&&!palette.highContrast){background=blend(palette.selected,palette.hover,hot);foreground=palette.accent;}
        }
        rounded(dc,r,static_cast<float>(px(9)),background,palette.highContrast?palette.line:background,palette.highContrast);
        if(disabled) foreground=blend(palette.canvas,palette.muted,.75);
        auto glyph=[&](Icon kind,int x,int size){icon(dc,kind,static_cast<float>(px(x)),static_cast<float>((r.bottom-px(size))/2),static_cast<float>(px(size)),foreground);};
        int wide=MulDiv(r.right,96,dpi);
        RECT textRect=r; textRect.left+=px(8);textRect.right-=px(8);
        std::wstring text=windowText(item.hwndItem);
        if(id==Remove&&!palette.highContrast) foreground=palette.danger;
        if(id==Undo&&!disabled&&!palette.highContrast) foreground=palette.accent;
        if(onRail) {
            Icon kind=id==OpenStopwatch?Icon::Stopwatch:id==OpenPrayer?Icon::Moon:id==OpenPower?Icon::Power:id==OpenSettings?Icon::Settings:
                id==About?Icon::Info:id==OpenCalendar?Icon::Sync:Icon::Calendar;
            if(compact)glyph(kind,(wide-20)/2,20);
            else {
                glyph(kind,14,19);textRect.left=px(46);
                if(id==OpenPrayer) {
                    text=L"Prayer times";RECT detail=textRect;
                    textRect.bottom=r.bottom/2+px(1);detail.top=textRect.bottom-px(1);detail.right=r.right-px(3);
                    label(dc,prayers.summary(),detail,smallFont,palette.highContrast?foreground:palette.mint);
                }
                if(id==OpenCalendar&&width<870)text=L"Google sync";
                label(dc,text,textRect,normal,foreground);
            }
        } else if((id==Add&&!editingId)||id==Schedule) {
            Icon kind=id==Add?Icon::Plus:Icon::Calendar;
            if(wide<60)glyph(kind,(wide-18)/2,18);
            else {glyph(kind,12,16);textRect.left=px(35);textRect.right=r.right;label(dc,text,textRect,id==Add?bold:smallFont,foreground);}
        } else label(dc,text,textRect,id==Add?bold:smallFont,foreground,DT_CENTER);
        if((item.itemState&ODS_FOCUS)&&!(SendMessageW(item.hwndItem,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS)) {
            RECT ring=r;InflateRect(&ring,-px(2),-px(2));
            outlined(dc,ring,static_cast<float>(px(7)),id==Add?palette.accentText:onRail?palette.mint:palette.accent,static_cast<float>(px(2)));
        }
    }
    void drawRow(HDC dc,int index,const RECT& r) {
        Task* task=taskAt(index);if(!task)return;
        bool selected=(ListView_GetItemState(list,index,LVIS_SELECTED)&LVIS_SELECTED)!=0;
        double hot=task->id==hotTask?hotValue:0;
        COLORREF background=selected?palette.selected:palette.highContrast?palette.surface:blend(palette.surface,palette.hover,hot*.7);
        COLORREF foreground=selected&&palette.highContrast?palette.accentText:palette.text;
        COLORREF secondary=selected&&palette.highContrast?palette.accentText:palette.muted;
        RECT row=r;row.bottom-=px(6);rounded(dc,row,static_cast<float>(px(11)),background,palette.highContrast?palette.line:background,palette.highContrast);
        int middle=(row.top+row.bottom)/2,size=px(20),cx=r.left+px(18);
        RECT check={cx,middle-size/2,cx+size,middle-size/2+size};
        bool hotCheck=hot>0&&hotZone==1;
        COLORREF done=palette.highContrast?foreground:palette.mint;
        rounded(dc,check,size/2.f,task->completed?done:background,task->completed?done:hotCheck?palette.accent:secondary,true);
        if(task->completed||hotCheck)icon(dc,Icon::Check,static_cast<float>(cx+px(4)),static_cast<float>(check.top+px(4)),static_cast<float>(px(12)),
            task->completed?(palette.highContrast?background:palette.success):blend(background,palette.accent,hot));
        std::wstring detail;COLORREF detailColor=secondary;auto now=currentTime();
        auto join=[&](const std::wstring& part){if(part.empty())return;if(!detail.empty())detail+=L"  \u00b7  ";detail+=part;};
        if(task->dueAt) {
            bool overdue=!task->completed&&task->dueAt<now;
            if(overdue)join(L"Overdue");
            join(friendlyTaskTime(task->dueAt,now));
            if(!palette.highContrast&&!task->completed)detailColor=overdue?palette.danger:task->dueAt<query.dayEnd?palette.accent:secondary;
            if(task->reminderMinutes>=0&&!task->completed)join(reminderDescription(*task));
            if(task->repeat)join(repeatName(task->repeat));
        }
        if(static_cast<std::size_t>(index)<calendarStatuses.size()&&!calendarStatuses[index].empty())join(L"Calendar: "+calendarStatuses[index]);
        bool actions=hot>0||selected;
        RECT textRect={r.left+px(52),row.top,r.right-px(actions?122:52),row.bottom};
        if(!detail.empty()){textRect.top+=px(7);textRect.bottom=textRect.top+px(25);}
        label(dc,task->title,textRect,normal,task->completed?secondary:foreground,startsRightToLeft(task->title)?DT_LEFT|DT_RTLREADING:DT_LEFT);
        if(task->completed) {
            auto old=SelectObject(dc,normal);SIZE measure{};GetTextExtentPoint32W(dc,task->title.c_str(),static_cast<int>(task->title.size()),&measure);SelectObject(dc,old);
            int y=(textRect.top+textRect.bottom)/2+px(1);HPEN pen=CreatePen(PS_SOLID,1,secondary);old=SelectObject(dc,pen);
            MoveToEx(dc,textRect.left,y,nullptr);LineTo(dc,std::min(textRect.right,textRect.left+measure.cx),y);SelectObject(dc,old);DeleteObject(pen);
        }
        if(!detail.empty()){RECT meta{textRect.left,textRect.bottom-px(1),textRect.right,row.bottom-px(5)};label(dc,detail,meta,smallFont,detailColor);}
        auto action=[&](Icon kind,int zone,int right,COLORREF color,bool solid,double visible) {
            bool over=hot>0&&hotZone==zone&&!palette.highContrast;
            RECT box{r.right-px(right),middle-px(16),r.right-px(right)+px(32),middle+px(16)};
            COLORREF base=over?blend(background,palette.text,.1*hot):background;
            if(over)rounded(dc,box,static_cast<float>(px(8)),base,base,false);
            icon(dc,kind,static_cast<float>(box.left+px(7)),static_cast<float>(middle-px(9)),static_cast<float>(px(18)),blend(base,color,visible),solid);
        };
        if(actions) {
            double visible=selected?1:hot;
            action(Icon::Pencil,3,114,secondary,false,visible);
            action(Icon::Trash,4,78,hot>0&&hotZone==4&&!palette.highContrast?palette.danger:secondary,false,visible);
        }
        action(Icon::Star,5,42,task->starred?(palette.highContrast?foreground:palette.important):secondary,task->starred,1);
        if(selected&&GetFocus()==list&&!(SendMessageW(list,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS))
            outlined(dc,row,static_cast<float>(px(11)),palette.highContrast?palette.accentText:palette.accent,static_cast<float>(px(2)));
    }
    void paint(HDC dc) {
        RECT client{};GetClientRect(window,&client);fill(dc,client,palette.canvas);
        int saved=SaveDC(dc);SetViewportOrgEx(dc,0,-px(viewport.offset()),nullptr);
        fill(dc,rect(0,0,compact?width+1:rail,compact?railHeight:height),palette.rail);
        int brandY=compact?17:32;
        brandMark(dc,static_cast<float>(px(24)),static_cast<float>(px(brandY-1)),static_cast<float>(px(38)),palette.highContrast?palette.text:palette.mint,palette.rail);
        label(dc,L"Perch",rect(72,brandY,110,36),brand,palette.railText);
        if(!compact) {
            label(dc,L"A quiet place for what's next.",rect(24,78,rail-32,22),smallFont,palette.railMuted);
            fill(dc,rect(24,116,rail-48,1),palette.railSelected);
        }
        int content=rightEdge-mainX;
        int view=0;for(int i=0;i<taskListCount;++i)if(taskListFilters[i]==query.filter)view=i;
        static const wchar_t* taglines[]={L"Make room for what matters.",L"What needs you now.",L"Coming up, soonest first.",L"A little space for what matters most.",L"Small wins. Real progress."};
        label(dc,taskListNames[view],rect(mainX,headerY,stackedSearch?content:content-searchWidthForLayout()-24,44),title,palette.text);
        if(!stackedSearch)label(dc,taglines[view],rect(mainX,headerY+45,content,24),normal,palette.muted);
        auto field=[&](const RECT& box,int radius,bool enabled,bool focused) {
            rounded(dc,box,static_cast<float>(px(radius)),enabled?palette.surface:palette.disabledSurface,palette.line);
            if(focused)outlined(dc,box,static_cast<float>(px(radius)),palette.accent,static_cast<float>(px(2)));
        };
        HWND focused=GetFocus();int searchWidth=searchWidthForLayout();
        RECT searchBox=rect(rightEdge-searchWidth,searchY,searchWidth,42);field(searchBox,11,true,focused==search);
        icon(dc,Icon::Search,static_cast<float>(searchBox.left+px(12)),static_cast<float>(searchBox.top+px(12)),static_cast<float>(px(18)),palette.muted);
        field(rect(mainX,composerY,content,54),13,true,focused==input);
        if(scheduleOpen) {
            field(rect(mainX,dateY+21,dateWidth,36),10,true,focused==dueDate);
            field(rect(timeX,dateY+21,120,36),10,IsWindowEnabled(dueTime)!=FALSE,focused==dueTime);
        }
        std::wstring countText=dayapp::number(total)+(total==1?L" task":L" tasks");
        if(!query.search.empty())countText+=L" found";
        else if(query.filter==Filter::All)countText+=L"  \u00b7  "+dayapp::number(counts.active)+L" left to do";
        label(dc,countText,rect(mainX+2,countY,stackedActions?content:content-370,32),smallFont,palette.muted);
        fill(dc,rect(mainX,height-footer+4,content,1),palette.line);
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
        switch(message) {
        case WM_PAINT:{
            PAINTSTRUCT state{};HDC target=BeginPaint(hwnd,&state);RECT r{};GetClientRect(hwnd,&r);
            {Buffered buffer(target,r);self->paintList(buffer.dc());}
            EndPaint(hwnd,&state);return 0;}
        case WM_PRINTCLIENT:self->paintList(reinterpret_cast<HDC>(w));return 0;
        case WM_ERASEBKGND:return 1;
        case WM_SETFOCUS:case WM_KILLFOCUS:InvalidateRect(hwnd,nullptr,FALSE);break;
        case WM_MOUSEMOVE:self->hover({GET_X_LPARAM(l),GET_Y_LPARAM(l)});break;
        case WM_MOUSELEAVE:self->setHot(0,0);break;
        case WM_MOUSEWHEEL:case WM_VSCROLL:case WM_KEYDOWN:case LVM_ENSUREVISIBLE:case LVM_SCROLL: {
            if(self->refreshing||!self->total)break;
            // Let the list move without drawing, then ease the picture to the new position.
            DefSubclassProc(hwnd,WM_SETREDRAW,FALSE,0);
            LRESULT result=DefSubclassProc(hwnd,message,w,l);
            DefSubclassProc(hwnd,WM_SETREDRAW,TRUE,0);
            self->followScroll();
            if(message==WM_MOUSEWHEEL){POINT p{GET_X_LPARAM(l),GET_Y_LPARAM(l)};ScreenToClient(hwnd,&p);self->hover(p);}
            return result;}
        }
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
        if((header->hwndFrom==dueDate||header->hwndFrom==dueTime)&&header->code==DTN_DATETIMECHANGE) {
            if(header->hwndFrom==dueDate)updateScheduleControls();
            updateScheduleText();return 0;
        }
        if(header->hwndFrom==tooltip&&header->code==TTN_GETDISPINFOW) {
            // Names are already visible on wide layouts.
            HWND tool=reinterpret_cast<HWND>(header->idFrom);bool inComposer=tool==scheduleButton||tool==add;
            tooltipText=(inComposer?rightEdge-mainX<560:compact)?windowText(tool):std::wstring();
            reinterpret_cast<NMTTDISPINFOW*>(header)->lpszText=const_cast<wchar_t*>(tooltipText.c_str());return 0;
        }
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
        case LVN_ITEMCHANGED:if(!refreshing)updateActions();return 0;
        case NM_CLICK: {
            auto action=reinterpret_cast<NMITEMACTIVATE*>(header);if(action->iItem<0)return 0;
            ListView_SetItemState(list,action->iItem,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
            switch(zoneAt(action->ptAction.x)) {
            case 1:toggle(false);break;case 3:startEdit();break;case 4:deleteSelected();break;case 5:toggle(true);break;
            }
            return 0;
        }
        case NM_DBLCLK: { auto action=reinterpret_cast<NMITEMACTIVATE*>(header);
            if(action->iItem>=0&&zoneAt(action->ptAction.x)==2)startEdit();
            return 0;}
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
        if(ctrl&&message.wParam=='K'){notch.showFeatures(window);return true;}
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
    void settingsMenu(POINT point,bool fromTray,HWND owner=nullptr) {
        const bool fromNotch=owner!=nullptr;
        if(!owner)owner=window;
        HMENU menu=CreatePopupMenu(),shortcuts=CreatePopupMenu(),looks=CreatePopupMenu();
        if(!menu||!shortcuts||!looks)return;
        auto item=[&](int id,const wchar_t* text,bool checked=false,bool enabled=true) {
            AppendMenuW(menu,MF_STRING|(checked?MF_CHECKED:0)|(enabled?0:MF_GRAYED),id,text);
        };
        auto separator=[&]{AppendMenuW(menu,MF_SEPARATOR,0,nullptr);};
        if(fromTray&&!fromNotch) {
            item(OpenWindow,L"Open Perch");SetMenuDefaultItem(menu,OpenWindow,FALSE);
            item(QuickCapture,L"Quick capture");separator();
        }
        if(!fromNotch)item(ShowFeatures,L"All features\tCtrl+K");
        item(ToggleNotch,L"Show notch",settings.notch);
        item(ToggleNotchPrayer,L"Show next prayer in the notch",settings.notchPrayer);
        for(int i=0;i<captureShortcutCount;++i)AppendMenuW(shortcuts,MF_STRING|(settings.shortcut==i?MF_CHECKED:0),ShortcutBase+i,captureShortcuts()[i].name);
        AppendMenuW(menu,MF_POPUP|MF_STRING,reinterpret_cast<UINT_PTR>(shortcuts),L"Quick capture shortcut");
        static const wchar_t* looksNames[]={L"Use Windows setting",L"Light",L"Dark"};
        for(int i=0;i<3;++i)AppendMenuW(looks,MF_STRING|(settings.appearance==i?MF_CHECKED:0),AppearanceBase+i,looksNames[i]);
        AppendMenuW(menu,MF_POPUP|MF_STRING,reinterpret_cast<UINT_PTR>(looks),L"Appearance");
        item(ToggleStartup,options.installed?L"Start with Windows":L"Start with Windows (not for portable copies)",options.installed&&startup.enabled(currentExecutable()),options.installed);
        separator();
        item(BackupCommand,L"Back up tasks...");item(ImportCommand,L"Import tasks...");item(ExportCommand,L"Export to a spreadsheet...");item(OpenDataFolder,L"Open data folder");
        separator();item(ExitWindow,L"Exit Perch");
        SetForegroundWindow(owner);
        int choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON|(fromTray?0:TPM_BOTTOMALIGN),point.x,point.y,0,owner,nullptr);
        DestroyMenu(menu);PostMessageW(owner,WM_NULL,0,0);
        settingsCommand(choice);
    }
    void settingsCommand(int choice) {
        switch(choice) {
        case OpenWindow:restoreFromTray();break;
        case QuickCapture:notch.capture(window);break;
        case ShowFeatures:notch.showFeatures(window);break;
        case ToggleNotch:setNotch(!settings.notch);notice(settings.notch?L"The notch is at the top of this screen.":L"Notch hidden.");break;
        case ToggleNotchPrayer:
            settings.notchPrayer=!settings.notchPrayer;settings.save();notch.refresh();
            if(settings.notchPrayer&&!prayers.remindersConfigured()){notice(L"Set your city in Prayer times to show the next prayer.");prayers.show(window);}
            break;
        case AppearanceBase:case AppearanceBase+1:case AppearanceBase+2:
            settings.appearance=choice-AppearanceBase;settings.save();applyAppearance();break;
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
    static BOOL CALLBACK announceTheme(HWND target,LPARAM) {SendMessageW(target,WM_SETTINGCHANGE,0,0);return TRUE;}
    void applyAppearance() {appearance()=settings.appearance;EnumThreadWindows(GetCurrentThreadId(),announceTheme,0);}
    void rememberPlacement() {
        if(restoreMaximized)return; // started hidden and never shown
        WINDOWPLACEMENT place{};place.length=sizeof(place);
        if(!IsWindow(window)||!GetWindowPlacement(window,&place))return;
        bool maximized=IsZoomed(window)||(IsIconic(window)&&(place.flags&WPF_RESTORETOMAXIMIZED));
        RECT r=place.rcNormalPosition;
        if(!maximized&&!IsIconic(window))GetWindowRect(window,&r);
        if(settings.windowMaximized==maximized&&EqualRect(&settings.windowPlace,&r))return;
        settings.windowPlace=r;settings.windowMaximized=maximized;
        try {settings.savePlacement();}catch(const std::exception&){} // closing matters more than the remembered size
    }
    void restoreFromTray() {
        ShowWindow(window,restoreMaximized?SW_SHOWMAXIMIZED:IsIconic(window)?SW_RESTORE:SW_SHOW);restoreMaximized=false;
        SetForegroundWindow(window);
    }
    static BOOL CALLBACK hideOwnedWindow(HWND child,LPARAM owner) {
        if(child==reinterpret_cast<HWND>(owner)||GetWindow(child,GW_OWNER)==reinterpret_cast<HWND>(owner))ShowWindow(child,SW_HIDE);
        return TRUE;
    }
    // Closing only puts the workspace away. Reminders, focus, power schedules and the notch continue.
    void closeToTray() {
        rememberPlacement();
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
        if(!active.empty()&&!ui::confirmMessage(IsWindowVisible(window)?window:nullptr,L"Exit Perch",L"Exit and stop what's running?",active+L"\nTask and Adhan reminders pause until you open Perch again.",L"Exit Perch"))return;
        exitNow();
    }
    void exitNow() {rememberPlacement();powerWindow.cancelForExit();DestroyWindow(window);}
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
            if(LOWORD(w)==Search&&HIWORD(w)==EN_CHANGE){SetTimer(window,1,90,nullptr);return 0;}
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
            HDC dc=reinterpret_cast<HDC>(w);HWND source=reinterpret_cast<HWND>(l);
            // These names serve screen readers; the fields already show a hint.
            SetTextColor(dc,source==searchLabel||source==inputLabel?palette.canvas:source==statusText&&failed?palette.danger:palette.muted);
            SetBkColor(dc,palette.canvas);return reinterpret_cast<LRESULT>(canvasBrush);}
        case WM_PAINT: {
            PAINTSTRUCT state{};HDC target=BeginPaint(window,&state);
            if(!IsRectEmpty(&state.rcPaint)){Buffered buffer(target,state.rcPaint);paint(buffer.dc());}
            EndPaint(window,&state);return 0;}
        case WM_PRINTCLIENT:paint(reinterpret_cast<HDC>(w));return 0;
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
    const auto& saved=impl_->settings;RECT place=saved.windowPlace,shown{};
    // Ignore a remembered place on a display that is no longer connected.
    MONITORINFO display{};display.cbSize=sizeof(display);
    HMONITOR monitor=IsRectEmpty(&place)?nullptr:MonitorFromRect(&place,MONITOR_DEFAULTTONULL);
    bool remembered=monitor&&GetMonitorInfoW(monitor,&display)&&IntersectRect(&shown,&place,&display.rcWork)&&
        shown.right-shown.left>120&&shown.bottom-shown.top>80&&place.top>=display.rcWork.top-8;
    RECT work{};SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);w=std::min(w,static_cast<int>(work.right-work.left));h=std::min(h,static_cast<int>(work.bottom-work.top));
    HWND window=CreateWindowExW(WS_EX_CONTROLPARENT,wc.lpszClassName,L"Perch",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN|WS_VSCROLL,
        remembered?place.left:work.left+(work.right-work.left-w)/2,remembered?place.top:work.top+(work.bottom-work.top-h)/2,
        remembered?place.right-place.left:w,remembered?place.bottom-place.top:h,nullptr,nullptr,instance,impl_.get());
    if(!window)throw std::runtime_error("Could not create the Perch window.");
    if(remembered&&saved.windowMaximized) {
        if(showCommand==SW_HIDE)impl_->restoreMaximized=true;
        else if(showCommand==SW_SHOWNORMAL||showCommand==SW_SHOWDEFAULT||showCommand==SW_SHOW)showCommand=SW_SHOWMAXIMIZED;
    }
    ShowWindow(window,showCommand);UpdateWindow(window);if(showCommand!=SW_HIDE)SetFocus(impl_->input);return window;
}
bool MainWindow::translate(MSG& message) {
    try {return impl_->translate(message);} catch(const std::exception& error){impl_->report(error);return true;}
}
}
