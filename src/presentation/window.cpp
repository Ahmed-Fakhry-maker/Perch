#include "window.h"
#include "stopwatch_window.h"
#include "calendar_window.h"
#include "local_calendar_window.h"
#include "prayer_window.h"
#include "power_window.h"
#include "theme.h"
#include "responsive_layout.h"
#include "message_dialog.h"
#include <uxtheme.h>
#include "../platform/reminder.h"
#include "../platform/prayer_background.h"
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
               PreviousPage = 301, NextPage, OpenStopwatch, OpenCalendar, OpenPower, OpenLocalCalendar, OpenPrayer };
enum Command { CompleteCommand = 401, StarCommand, EditCommand, DeleteCommand };
const UINT updateTaskListsMessage = WM_APP + 37;
const int reminderOffsets[] = {-1,0,5,15,30,60,1440};
const wchar_t* reminderNames[] = {L"No reminder",L"At task time",L"5 minutes before",L"15 minutes before",L"30 minutes before",L"1 hour before",L"1 day before"};
const wchar_t* taskListNames[] = {L"All tasks", L"Important", L"Completed"};
const Filter taskListFilters[] = {Filter::All, Filter::Important, Filter::Completed};
std::wstring reminderDescription(const Task& task) {
    if (task.reminderMinutes < 0) return L"No reminder";
    std::wstring result = task.reminderMinutes == 0 ? L"Reminder at task time" :
        L"Reminder " + dayapp::number(task.reminderMinutes) + L" min before";
    if (task.reminderDeliveredAt) result += L" (delivered)";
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

struct MainWindow::Impl {
    TaskRepository& repository;
    TaskService service;
    CalendarSyncService calendarSync;
    CalendarWindow calendarWindow;
    GoogleClock googleClock{true};
    LocalCalendarWindow localCalendar;
    PrayerWindow prayers;
    PrayerTray prayerTray;
    bool automaticPrayerStartup=false,startupKnown=false,startupRegistered=false,prayerBackgroundOnly=false;
    DWORD startupRetryStarted=0;
    bool startupRetryPending=false;
    const UINT taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");
    CalendarSyncRepository& calendarRepository;
    std::vector<std::wstring> calendarStatuses;
    StopwatchWindow stopwatch;
    PowerWindow powerWindow;
    HWND stopwatchButton = nullptr;
    HWND calendarButton = nullptr;
    HWND localCalendarButton = nullptr;
    HWND prayerButton = nullptr;
    HWND powerButton = nullptr;
    std::wstring dataDirectory;
    HWND window = nullptr, input = nullptr, search = nullptr, list = nullptr;
    HWND taskListsLabel = nullptr, taskLists = nullptr, about = nullptr;
    HWND add = nullptr, cancel = nullptr, undo = nullptr, edit = nullptr, star = nullptr, remove = nullptr, complete = nullptr;
    HWND searchLabel = nullptr, inputLabel = nullptr, statusText = nullptr;
    HWND previousPage = nullptr, nextPage = nullptr, pageText = nullptr;
    HWND dueDateLabel = nullptr, dueDate = nullptr, dueTimeLabel = nullptr, dueTime = nullptr;
    HWND reminderLabel = nullptr, reminder = nullptr, reminderHint = nullptr;
    HFONT normal = nullptr, smallFont = nullptr, title = nullptr, bold = nullptr, brand = nullptr;
    HBRUSH surfaceBrush = nullptr, canvasBrush = nullptr, railBrush = nullptr;
    HIMAGELIST rowHeight = nullptr;
    Palette palette;
    Query query;
    Counts counts;
    int total = 0, offset = 0, dpi = 96, width = 1100, height = 740, rail = 218, mainX = 258;
    int listTop = 365, pageSize = 128;
    bool compact=false,stackedSearch=false,stackedSchedule=false,stackedActions=false;
    int rightEdge=0,headerY=35,searchY=57,composerY=165,dateY=230,reminderY=230;
    int hintY=295,shortcutY=317,countY=339,dateWidth=190,timeX=0;
    std::vector<Task> cache;
    TaskId editingId = 0;
    bool refreshing = false, failed = false, showingReminder = false;
    HWND hovered = nullptr;
    std::wstring status = L"All changes saved on this device.";
    explicit Impl(TaskRepository& repository, CalendarSyncRepository& calendarRepository, std::wstring directory, std::unique_ptr<CalendarGateway> gateway,bool startup)
        : repository(repository), service(repository), calendarSync(calendarRepository,std::move(gateway)), calendarWindow(calendarSync), localCalendar(googleClock), prayers(googleClock,directory), automaticPrayerStartup(startup), calendarRepository(calendarRepository), dataDirectory(std::move(directory)) { palette.update(); }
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
        for (HWND control : {input, search, list, taskLists, about, stopwatchButton, calendarButton, localCalendarButton, prayerButton, powerButton, add, cancel, undo, edit, star, remove, complete, previousPage, nextPage, dueDate, dueTime, reminder})
            if (control) SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(normal), TRUE);
        for (HWND control : {searchLabel, inputLabel, statusText, pageText, dueDateLabel, dueTimeLabel, reminderLabel, reminderHint}) if (control) SendMessageW(control,WM_SETFONT,reinterpret_cast<WPARAM>(smallFont),TRUE);
        if(reminder) { SendMessageW(reminder,CB_SETITEMHEIGHT,static_cast<WPARAM>(-1),px(34)); SendMessageW(reminder,CB_SETITEMHEIGHT,0,px(34)); }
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
        resetSchedule();
        list=CreateWindowExW(0,WC_LISTVIEWW,L"Tasks",WS_CHILD|WS_VISIBLE|WS_TABSTOP|LVS_REPORT|LVS_OWNERDATA|LVS_NOCOLUMNHEADER|LVS_SINGLESEL|LVS_SHOWSELALWAYS,
            0,0,0,0,window,reinterpret_cast<HMENU>(Tasks),nullptr,nullptr);
        ListView_SetExtendedListViewStyle(list,LVS_EX_FULLROWSELECT);
        ListView_SetBkColor(list,palette.canvas); ListView_SetTextBkColor(list,palette.canvas); ListView_SetTextColor(list,palette.text);
        LVCOLUMNW column{}; column.mask=LVCF_WIDTH|LVCF_TEXT; column.cx=px(600); column.pszText=const_cast<wchar_t*>(L"Task"); ListView_InsertColumn(list,0,&column);
        complete=button(L"Complete",Complete); edit=button(L"Edit",Edit); star=button(L"Mark important",Star); remove=button(L"Delete",Remove);
        reminderHint=fieldLabel(L"Reminders work while Perch is open, including minimized.");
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
        for(HWND combo:{reminder,taskLists}) {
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
        if(index<0||index>=3) return L"";
        int count=index==0?counts.all:index==1?counts.important:counts.completed;
        std::wstring countText=compact&&count>=1000?dayapp::number(count/1000)+L"k":dayapp::number(count);
        return std::wstring(taskListNames[index])+L" ("+countText+L")";
    }
    void updateTaskLists() {
        // Leave an open popup intact during background refreshes.
        if(SendMessageW(taskLists,CB_GETDROPPEDSTATE,0,0)) return;
        for(int i=0;i<3;++i) {
            int length=static_cast<int>(SendMessageW(taskLists,CB_GETLBTEXTLEN,i,0));
            std::vector<wchar_t> text(static_cast<std::size_t>(std::max(0,length))+1);
            if(length>=0) SendMessageW(taskLists,CB_GETLBTEXT,i,reinterpret_cast<LPARAM>(text.data()));
            std::wstring name=comboChoice(taskLists,i);
            if(name!=text.data()) {
                SendMessageW(taskLists,CB_DELETESTRING,i,0);
                SendMessageW(taskLists,CB_INSERTSTRING,i,reinterpret_cast<LPARAM>(name.c_str()));
            }
        }
        for(int i=0;i<3;++i) if(taskListFilters[i]==query.filter) SendMessageW(taskLists,CB_SETCURSEL,i,0);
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
        stackedSearch=content<620;stackedSchedule=content<520;stackedActions=content<420;
        headerY=compact?266:35;
        searchY=stackedSearch?headerY+111:57;
        int inputLabelY=stackedSearch?searchY+64:136;
        composerY=inputLabelY+29;dateY=composerY+65;
        reminderY=dateY+(stackedSchedule?67:0);
        hintY=reminderY+65;shortcutY=hintY+30;countY=shortcutY+27;
        int pageY=countY+(stackedSearch?27:-4);
        listTop=pageY+34;
        int footer=stackedActions?158:114;
        height=viewport.begin(window,dpi,std::max(compact?0:640,listTop+180+footer));
        if(compact) {
            place(taskListsLabel,200,12,width-224,22);place(taskLists,200,40,width-224,190);
            int toolWidth=(width-60)/2,index=0;
            for(HWND tool:{stopwatchButton,localCalendarButton,prayerButton,calendarButton,powerButton,about}) {
                place(tool,24+(index%2)*(toolWidth+12),100+(index/2)*44,toolWidth,36);++index;
            }
        } else {
            place(taskListsLabel,28,145,rail-48,22);place(taskLists,16,174,rail-32,190);
            int toolY=239;
            for(HWND tool:{stopwatchButton,localCalendarButton,prayerButton,calendarButton,powerButton}) {
                place(tool,16,toolY,rail-32,46);toolY+=54;
            }
            place(about,16,height-67,rail-32,36);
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
        place(reminderLabel,reminderX,reminderY,rightEdge-reminderX,18);place(reminder,reminderX,reminderY+21,rightEdge-reminderX,250);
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
    void refresh(bool keepSelection = true) {
        refreshing=true;
        int selection=keepSelection?ListView_GetNextItem(list,-1,LVNI_SELECTED):-1;
        try {
            Counts nextCounts=repository.counts(); int nextTotal=repository.count(query);
            int nextOffset=nextTotal>0?std::min(offset,((nextTotal-1)/pageSize)*pageSize):0;
            auto nextRows=nextTotal>0?repository.page(query,nextOffset,pageSize):std::vector<Task>{};
            counts=nextCounts; total=nextTotal; offset=nextOffset; cache=std::move(nextRows);
            int visibleCount=static_cast<int>(cache.size());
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
    }
    void resetSchedule() {
        SYSTEMTIME local=localTaskTime(currentTime()+3600);
        DateTime_SetSystemtime(dueDate,GDT_VALID,&local);
        DateTime_SetSystemtime(dueDate,GDT_NONE,nullptr);
        DateTime_SetSystemtime(dueTime,GDT_VALID,&local);
        SendMessageW(reminder,CB_SETCURSEL,0,0);
        updateScheduleControls();
    }
    void armReminder() {
        KillTimer(window,2);
        if(prayerBackgroundOnly)return;
        std::int64_t next=repository.nextReminderAt();
        if(!next) return;
        std::int64_t seconds=std::max<std::int64_t>(1,std::min<std::int64_t>(60,next-currentTime()));
        if(!SetTimer(window,2,static_cast<UINT>(seconds*1000),nullptr))
            throw std::runtime_error("Could not start reminders. Reopen Perch to try again.");
    }
    void checkReminder() {
        KillTimer(window,2);
        if(prayerBackgroundOnly)return;
        if(showingReminder || !IsWindowEnabled(window)) { SetTimer(window,2,1000,nullptr); return; }
        try {
            auto pending=repository.dueReminders(currentTime(),1);
            if(!pending.empty()) {
                showingReminder=true;
                MessageBeep(MB_ICONINFORMATION);
                bool shown=ui::showMessage(window,L"Perch task reminder",L"Time for your task",
                    taskReminderText(pending.front()));
                showingReminder=false;
                if(!shown) throw std::runtime_error("Could not show the task reminder. Perch will retry shortly.");
                repository.markReminderDelivered(pending.front(),currentTime());
                refresh();
            }
            armReminder();
        } catch(...) { showingReminder=false; SetTimer(window,2,60000,nullptr); throw; }
    }
    void cancelEdit() {
        editingId=0; SetWindowTextW(input,L""); SetWindowTextW(inputLabel,L"Quick add"); SetWindowTextW(add,L"Add task");
        resetSchedule();
        SendMessageW(input,EM_SETCUEBANNER,TRUE,reinterpret_cast<LPARAM>(L"What would you like to get done?")); layout();
    }
    void save() {
        std::wstring value=windowText(input);
        bool wasEditing=editingId!=0;
        SYSTEMTIME date{}, time{}; std::int64_t dueAt=0; int minutes=-1;
        if (DateTime_GetSystemtime(dueDate,&date)==GDT_VALID) {
            if (DateTime_GetSystemtime(dueTime,&time)!=GDT_VALID) throw std::invalid_argument("Choose a task time.");
            date.wHour=time.wHour; date.wMinute=time.wMinute; date.wSecond=time.wSecond; dueAt=taskTimeFromLocal(date);
            int choice=static_cast<int>(SendMessageW(reminder,CB_GETCURSEL,0,0));
            minutes=choice>=0&&choice<7?reminderOffsets[choice]:-1;
        }
        if (editingId) service.edit(editingId,value,dueAt,minutes); else service.add(value,dueAt,minutes);
        calendarSync.changed();
        cancelEdit();
        if (!wasEditing) {
            query.filter=Filter::All; query.search.clear(); SetWindowTextW(search,L""); KillTimer(window,1);
            offset=(counts.important/pageSize)*pageSize;
        }
        refresh(wasEditing);
        if (!wasEditing && total>0) {
            int newRow=counts.important%pageSize;
            ListView_SetItemState(list,newRow,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
            ListView_EnsureVisible(list,newRow,FALSE);
        }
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
            updateScheduleControls();
        }
        layout(); SetFocus(input); SendMessageW(input,EM_SETSEL,0,-1);
        notice(L"Make your changes, then press Enter to save.");
    }
    void toggle(bool important) {
        TaskId id=selectedId(); if (!id) return;
        if (important) service.toggleStarred(id); else service.toggleCompleted(id);
        if(!important)calendarSync.changed();
        refresh(); notice(L"All changes saved on this device.");
    }
    void deleteSelected() {
        TaskId id=selectedId(); if (!id) return;
        service.remove(id);calendarSync.changed(); if (editingId==id) cancelEdit(); refresh(); notice(L"Task deleted. Undo is here if you need it.");
    }
    void undoLast() {
        if (!service.canUndo()) return;
        service.undo();calendarSync.changed(); cancelEdit(); refresh(); notice(L"Last change undone. All changes saved.");
    }
    void setFilter(Filter filter) {
        query.filter=filter; offset=0; cancelEdit(); refresh(false);
        ListView_EnsureVisible(list,0,FALSE); notice(L"All changes saved on this device.");
    }
    void changePage(int direction) {
        int next=offset+direction*pageSize;
        if(next<0||next>=total)return;
        offset=next; cancelEdit(); refresh(false); ListView_EnsureVisible(list,0,FALSE); SetFocus(list);
    }
    void aboutDialog() {
        std::wstring text=L"Perch 1.1\nA little less to do.\n\n"
            L"Ctrl+N  Add a task\nCtrl+F  Search\nF2  Edit the selected task\nSpace  Complete or reopen\nCtrl+S  Mark or unmark important\nDelete  Delete the selected task\nCtrl+Z  Undo the last task change (outside text fields)\nEscape  Cancel editing or clear search\n\n"
            L"Ctrl+Left / Ctrl+Right  Previous / next task page\nCtrl+Shift+T  Open stopwatch\n\n"
            L"Set an optional task date, time and reminder when adding or editing.\nTask reminders work while the Perch window is open (including minimized).\nMissed task reminders appear when you next open Perch.\nAdhan reminders keep running after closing the window and start with Windows.\nUse the tray icon to reopen or exit. Set Adhan to Off to disable automatic startup.\n\n"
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
        }
    }
    void drawButton(const DRAWITEMSTRUCT& item) {
        int id=static_cast<int>(item.CtlID); RECT r=item.rcItem;
        bool disabled=(item.itemState&ODS_DISABLED)!=0, pressed=(item.itemState&ODS_SELECTED)!=0;
        bool hot=hovered==item.hwndItem&&!disabled;
        bool onRail=id==About||id==OpenStopwatch||id==OpenCalendar||id==OpenLocalCalendar||id==OpenPower||id==OpenPrayer;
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
                Icon kind=id==OpenStopwatch?Icon::Stopwatch:id==OpenPrayer?Icon::Moon:id==OpenPower?Icon::Power:Icon::Calendar;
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
            meta.top+=px(18);meta.bottom+=px(18);std::wstring reminder=task->dueAt?reminderDescription(*task):L"";
            if(hasCalendarStatus){if(!reminder.empty())reminder+=L" | ";reminder+=L"Calendar: "+calendarStatuses[index];}
            label(draw.nmcd.hdc,reminder,meta,smallFont,secondary);
        }
        icon(draw.nmcd.hdc,Icon::Star,static_cast<float>(r.right-px(41)),static_cast<float>(r.top+px(23)),static_cast<float>(px(18)),task->starred?(palette.highContrast?foreground:palette.important):secondary,task->starred);
        if(selected&&GetFocus()==list) { RECT focus=row;InflateRect(&focus,-px(3),-px(3));DrawFocusRect(draw.nmcd.hdc,&focus); }
    }
    void paint(HDC dc) {
        RECT client{};GetClientRect(window,&client);fill(dc,client,palette.canvas);
        int saved=SaveDC(dc);SetViewportOrgEx(dc,0,-px(viewport.offset()),nullptr);
        fill(dc,rect(0,0,compact?width:rail,compact?244:height),palette.rail);
        int brandY=compact?18:35;
        RECT logo=rect(24,brandY,36,36);rounded(dc,logo,static_cast<float>(px(11)),palette.accent,palette.accent,false);
        icon(dc,Icon::Check,static_cast<float>(px(32)),static_cast<float>(px(brandY+8)),static_cast<float>(px(20)),palette.accentText);
        label(dc,L"Perch",rect(70,brandY,rail-78,36),brand,palette.railText);
        label(dc,L"A little less to do.",rect(24,compact?62:83,rail-40,22),smallFont,palette.railMuted);
        if(!compact) {
            fill(dc,rect(24,122,rail-48,1),palette.railSelected);
            if(height>780) {
                label(dc,L"One thing at a time.",rect(28,height-138,rail-48,22),bold,palette.railText);
                label(dc,L"Each tick is a little lighter.",rect(28,height-111,rail-48,20),smallFont,palette.railMuted);
            }
        }
        int content=rightEdge-mainX;
        std::wstring heading=query.filter==Filter::All?L"All tasks":query.filter==Filter::Important?L"Important":L"Completed";
        label(dc,heading,rect(mainX,headerY,stackedSearch?content:content-searchWidthForLayout()-24,44),title,palette.text);
        label(dc,query.filter==Filter::Completed?L"Small wins. Real progress.":query.filter==Filter::Important?L"A little space for what matters most.":L"Make room for what matters.",rect(mainX,headerY+50,content,24),normal,palette.muted);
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
            {{0xAA0DF00D,0,nullptr},L"Edit task",L"F2",Icon::Pencil},
            {{0xAA0DF00D,0,nullptr},L"Delete task",L"Delete",Icon::Trash}};
        const int commands[]={CompleteCommand,StarCommand,EditCommand,DeleteCommand};
        MENUINFO info{};info.cbSize=sizeof(info);info.fMask=MIM_BACKGROUND;info.hbrBack=surfaceBrush;SetMenuInfo(menu,&info);
        for(int i=0;i<4;++i) {
            if(i==3)AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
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
                if(task&&task->dueAt) accessible+=L", task time "+formattedTaskTime(task->dueAt)+L", "+reminderDescription(*task);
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
        if(prayers.translate(message))return true;
        if(localCalendar.translate(message))return true;
        if(powerWindow.translate(message))return true;
        if(calendarWindow.translate(message))return true;
        if(stopwatch.translate(message))return true;
        if(message.message!=WM_KEYDOWN)return false;
        bool ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0;
        if(ctrl&&(GetKeyState(VK_SHIFT)&0x8000)&&message.wParam=='T'){stopwatch.show(window);return true;}
        HWND focused=GetFocus();
        if(ctrl&&message.wParam=='N'){cancelEdit();SetFocus(input);return true;}
        if(ctrl&&message.wParam=='F'){SetFocus(search);SendMessageW(search,EM_SETSEL,0,-1);return true;}
        if(ctrl&&message.wParam=='Z'&&focused!=input&&focused!=search){undoLast();return true;}
        if(message.wParam==VK_ESCAPE){
            if(((focused==reminder||focused==taskLists)&&SendMessageW(focused,CB_GETDROPPEDSTATE,0,0))||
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
    void updatePrayerBackground() {
        bool enabled=prayers.remindersEnabled();
        if(enabled) {
            if(!prayerTray.add(window))notice(L"Could not add the Adhan tray icon. Keep Perch open for reminders.",true);
        } else prayerTray.remove();
        if(!automaticPrayerStartup||(startupRetryPending&&static_cast<DWORD>(GetTickCount()-startupRetryStarted)<60000)||
           (startupKnown&&startupRegistered==enabled))return;
        try {
            wchar_t executable[32768]{};
            DWORD length=GetModuleFileNameW(nullptr,executable,32768);
            if(!length||length>=32768)throw std::runtime_error("Could not find Perch for automatic Adhan startup.");
            registerPrayerStartup(enabled,executable);
            startupRegistered=enabled;startupKnown=true;startupRetryPending=false;
        } catch(const std::exception& error) {startupRetryStarted=GetTickCount();startupRetryPending=true;report(error);}
    }
    void restoreFromTray() {
        prayerBackgroundOnly=false;
        ShowWindow(window,IsIconic(window)?SW_RESTORE:SW_SHOW);
        SetForegroundWindow(window);armReminder();
    }
    static BOOL CALLBACK hideOwnedWindow(HWND child,LPARAM owner) {
        if(child==reinterpret_cast<HWND>(owner)||GetWindow(child,GW_OWNER)==reinterpret_cast<HWND>(owner))ShowWindow(child,SW_HIDE);
        return TRUE;
    }
    void closeToPrayerTray() {
        powerWindow.cancelForExit();
        updatePrayerBackground();
        if(!prayers.remindersEnabled()||!prayerTray.active()){DestroyWindow(window);return;}
        prayerBackgroundOnly=true;KillTimer(window,2);
        // Owned tool windows must close visually as well, while their saved settings stay intact.
        EnumThreadWindows(GetCurrentThreadId(),hideOwnedWindow,reinterpret_cast<LPARAM>(window));
    }
    LRESULT dispatch(UINT message,WPARAM w,LPARAM l) {
        if(taskbarCreated&&message==taskbarCreated){prayerTray.shellRestarted();updatePrayerBackground();return 0;}
        switch(message) {
        case WM_CREATE: {
            dpi=ui::windowDpi(window);
            controls();SetWindowSubclass(list,listProcedure,1,reinterpret_cast<DWORD_PTR>(this));layout();calendarSync.attach(window);
            googleClock.sync();
            if(!SetTimer(window,4,1000,nullptr))throw std::runtime_error("Could not start automatic clock synchronization.");
            updatePrayerBackground();
            if(prayerBackgroundOnly&&(!prayers.remindersEnabled()||!prayerTray.active())) {
                // A stale sign-in entry must not leave an invisible, unreachable process.
                if(!prayers.remindersEnabled())PostMessageW(window,WM_COMMAND,exitPerchCommand,0);
                else PostMessageW(window,restorePerchMessage,0,0);
            }
            return 0;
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
            if(LOWORD(w)==exitPerchCommand){powerWindow.cancelForExit();DestroyWindow(window);return 0;}
            if(LOWORD(w)==TaskLists&&(HIWORD(w)==CBN_SELENDOK||
               (HIWORD(w)==CBN_SELCHANGE&&!SendMessageW(taskLists,CB_GETDROPPEDSTATE,0,0)))) {
                int choice=static_cast<int>(SendMessageW(taskLists,CB_GETCURSEL,0,0));
                if(choice>=0&&choice<3&&query.filter!=taskListFilters[choice]) setFilter(taskListFilters[choice]);
                return 0;
            }
            if(LOWORD(w)==TaskLists&&HIWORD(w)==CBN_CLOSEUP){PostMessageW(window,updateTaskListsMessage,0,0);return 0;}
            if((LOWORD(w)==Input||LOWORD(w)==Search)&&(HIWORD(w)==EN_SETFOCUS||HIWORD(w)==EN_KILLFOCUS))InvalidateRect(window,nullptr,FALSE);
            if(LOWORD(w)==Search&&HIWORD(w)==EN_CHANGE){SetTimer(window,1,180,nullptr);return 0;}
            if(HIWORD(w)==BN_CLICKED)command(LOWORD(w));
            return 0;
        case updateTaskListsMessage:updateTaskLists();return 0;
        case restorePerchMessage:restoreFromTray();return 0;
        case prayerTrayMessage:
            if(LOWORD(l)==NIN_SELECT||LOWORD(l)==NIN_KEYSELECT||LOWORD(l)==WM_LBUTTONDBLCLK)restoreFromTray();
            else if(LOWORD(l)==WM_CONTEXTMENU) {
                UINT action=prayerTray.menu(window);
                if(action==1)restoreFromTray();
                else if(action==2&&IsWindowEnabled(window)) {powerWindow.cancelForExit();DestroyWindow(window);}
            }
            return 0;
        case WM_TIMER:
            if(w==1){KillTimer(window,1);query.search=windowText(search);offset=0;refresh(false);}
            else if(w==2)checkReminder();
            else if(w==4){
                googleClock.sync();prayers.tick();updatePrayerBackground();
                if(!showingReminder&&IsWindowEnabled(window)) {
                    showingReminder=true;
                    try {prayers.remind(window);showingReminder=false;}
                    catch(...) {showingReminder=false;throw;}
                }
            }
            else if(w==CalendarSyncService::timerId){calendarSync.tick();calendarWindow.update();if(!calendarSync.busy())refresh();}
            return 0;
        case CalendarSyncService::completedMessage:calendarSync.completed();calendarWindow.update();refresh();return 0;
        case WM_TIMECHANGE:armReminder();calendarSync.changed();googleClock.sync(ClockSync::Refresh);return 0;
        case WM_POWERBROADCAST:if(w==PBT_APMRESUMEAUTOMATIC){armReminder();calendarSync.changed();googleClock.sync(ClockSync::Refresh);}return TRUE;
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
        case WM_CLOSE:closeToPrayerTray();return 0;
        case WM_QUERYENDSESSION:return TRUE;
        case WM_ENDSESSION:if(w){powerWindow.cancelForExit();DestroyWindow(window);}return 0;
        case WM_DESTROY:prayerTray.remove();KillTimer(window,1);KillTimer(window,2);KillTimer(window,4);KillTimer(window,CalendarSyncService::timerId);PostQuitMessage(0);return 0;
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
MainWindow::MainWindow(TaskRepository& repository,CalendarSyncRepository& calendarRepository,std::wstring directory,std::unique_ptr<CalendarGateway> gateway,bool automaticPrayerStartup):impl_(new Impl(repository,calendarRepository,std::move(directory),std::move(gateway),automaticPrayerStartup)){}
MainWindow::~MainWindow()=default;
HWND MainWindow::create(HINSTANCE instance,int showCommand) {
    impl_->prayerBackgroundOnly=showCommand==SW_HIDE;
    WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.lpfnWndProc=Impl::procedure;wc.hInstance=instance;
    wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));wc.hIconSm=wc.hIcon;wc.lpszClassName=L"Perch.MainWindow";
    if(!RegisterClassExW(&wc))throw std::runtime_error("Could not register the Perch window.");
    HDC dc=GetDC(nullptr);int dpi=GetDeviceCaps(dc,LOGPIXELSX);ReleaseDC(nullptr,dc);
    int w=MulDiv(1100,dpi,96),h=MulDiv(770,dpi,96);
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
