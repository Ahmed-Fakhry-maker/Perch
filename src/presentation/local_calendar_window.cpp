#include "local_calendar_window.h"
#include "theme.h"
#include "responsive_layout.h"
#include "message_dialog.h"
#include "../domain/civil_calendar.h"
#include "../domain/umm_al_qura.h"
#include "../platform/task_time.h"
#include "../platform/google_time.h"
#include <commctrl.h>
#include <algorithm>

#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif

namespace dayapp {
namespace {
enum { DateField=801,TimeField,Today,Apply,Close,PrevGregorian,NextGregorian,PrevHijri,NextHijri,SyncClock,ForceWindows,FirstDay=900 };
const int firstAllowed=civil::gregorianDay({1971,1,1});
const int lastAllowed=civil::gregorianDay({2999,12,31});
}
struct LocalCalendarWindow::Impl {
    HWND window=nullptr,heading=nullptr,clock=nullptr,intro=nullptr,date=nullptr,time=nullptr,forceWindows=nullptr;
    HWND gregorianText=nullptr,hijriText=nullptr,dateLabel=nullptr,timeLabel=nullptr,note=nullptr;
    HWND today=nullptr,syncClock=nullptr,apply=nullptr,close=nullptr,monthTitle[2]{},kind[2]{},previous[2]{},next[2]{},cells[84]{};
    HFONT normal=nullptr,title=nullptr,large=nullptr;
    HBRUSH canvas=nullptr;
    ui::Palette palette;
    HBRUSH surface=nullptr;
    GoogleClock& googleClock;
    int dpi=96,selected=firstAllowed,todayDay=0,cellDays[84]{};
    civil::Date months[2]{{1971,1,1},{1390,11,1}};
    bool updating=false,pendingNow=false,followingToday=false;
    HWND hovered=nullptr;
    std::function<void(SYSTEMTIME)> onApply;
    explicit Impl(GoogleClock& source):googleClock(source){}
    ~Impl(){if(IsWindow(window))DestroyWindow(window);destroyFonts();if(canvas)DeleteObject(canvas);if(surface)DeleteObject(surface);}
    ui::ResponsiveLayout viewport;
    int px(int n)const{return MulDiv(n,dpi,96);}
    void destroyFonts(){for(auto f:{normal,title,large})if(f)DeleteObject(f);normal=title=large=nullptr;}
    void fonts() {
        destroyFonts();
        auto font=[&](int size,int weight){return CreateFontW(-px(size),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");};
        normal=font(14,FW_NORMAL);title=font(25,FW_SEMIBOLD);large=font(24,FW_SEMIBOLD);
        for(HWND child=GetWindow(window,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT))
            SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(child==heading?title:child==clock?large:normal),TRUE);
    }
    HWND label(const wchar_t* text,DWORD extra=0) {return CreateWindowExW(0,L"STATIC",text,WS_CHILD|WS_VISIBLE|extra,0,0,0,0,window,nullptr,nullptr,nullptr);}
    HWND button(const wchar_t* text,int id) {
        HWND child=CreateWindowExW(0,L"BUTTON",text,WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,0,0,0,0,window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),nullptr,nullptr);
        SetWindowSubclass(child,buttonProcedure,1,reinterpret_cast<DWORD_PTR>(this));return child;
    }
    static LRESULT CALLBACK buttonProcedure(HWND hwnd,UINT message,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data) {
        auto self=reinterpret_cast<Impl*>(data);int id=GetDlgCtrlID(hwnd);
        if(message==WM_GETDLGCODE && id>=FirstDay)return DefSubclassProc(hwnd,message,w,l)|DLGC_WANTARROWS;
        if(message==WM_KEYDOWN && id>=FirstDay) {
            int delta=w==VK_LEFT?-1:w==VK_RIGHT?1:w==VK_UP?-7:w==VK_DOWN?7:0;
            if(delta) {self->select(std::max(firstAllowed,std::min(lastAllowed,self->cellDays[id-FirstDay]+delta)));self->focusDay((id-FirstDay)/42);return 0;}
        }
        if(message==WM_MOUSEMOVE && self->hovered!=hwnd) {
            if(self->hovered)InvalidateRect(self->hovered,nullptr,FALSE);
            self->hovered=hwnd;TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};TrackMouseEvent(&track);InvalidateRect(hwnd,nullptr,FALSE);
        }
        if(message==WM_MOUSELEAVE){self->hovered=nullptr;InvalidateRect(hwnd,nullptr,FALSE);}
        if(message==WM_SETFOCUS){self->viewport.ensureVisible(hwnd);InvalidateRect(hwnd,nullptr,FALSE);}
        if(message==WM_KILLFOCUS)InvalidateRect(hwnd,nullptr,FALSE);
        if(message==WM_NCDESTROY)RemoveWindowSubclass(hwnd,buttonProcedure,1);
        return DefSubclassProc(hwnd,message,w,l);
    }
    void controls() {
        palette.update();canvas=CreateSolidBrush(palette.canvas);surface=CreateSolidBrush(palette.surface);
        heading=label(L"Calendar");clock=label(L"",SS_RIGHT);
        forceWindows=button(L"Force sync Windows",ForceWindows);
        intro=label(L"");
        for(int panel=0;panel<2;++panel) {
            kind[panel]=label(panel?L"Hijri - Umm al-Qura":L"Gregorian");
            previous[panel]=button(L"Previous",panel?PrevHijri:PrevGregorian);
            monthTitle[panel]=label(L"",SS_CENTER|SS_CENTERIMAGE);
            next[panel]=button(L"Next",panel?NextHijri:NextGregorian);
            for(int i=0;i<42;++i)cells[panel*42+i]=button(L"",FirstDay+panel*42+i);
        }
        gregorianText=label(L"");hijriText=label(L"");
        dateLabel=label(L"Gregorian date (YYYY-MM-DD)");
        date=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL,0,0,0,0,window,reinterpret_cast<HMENU>(DateField),nullptr,nullptr);
        timeLabel=label(L"Exact time (24-hour, HH:mm:ss)");
        time=CreateWindowExW(0,DATETIMEPICK_CLASSW,L"Exact time",WS_CHILD|WS_VISIBLE|WS_TABSTOP|DTS_TIMEFORMAT|DTS_UPDOWN,0,0,0,0,window,reinterpret_cast<HMENU>(TimeField),nullptr,nullptr);
        for(HWND control:{date,time})SetWindowSubclass(control,buttonProcedure,1,reinterpret_cast<DWORD_PTR>(this));
        SendMessageW(date,EM_LIMITTEXT,10,0);
        SendMessageA(time,DTM_SETFORMATA,0,reinterpret_cast<LPARAM>("HH:mm:ss"));
        note=label(L"");
        today=button(L"Now",Today);syncClock=button(L"Sync Google",SyncClock);apply=button(L"Use for task",Apply);close=button(L"Close",Close);
        fonts();tick();viewport.attach(window,[this]{layout();});
    }
    bool stacked=false;
    int panelWidth=0,panelTop=116,secondPanelTop=116;
    void place(HWND child,int x,int y,int w,int h){viewport.place(child,x,y,w,h);}
    void layout() {
        RECT r{};GetClientRect(window,&r);int width=MulDiv(r.right,96,dpi),content=width-48;
        stacked=width<740;
        bool narrow=width<520;
        int introY=narrow?160:stacked?108:66;
        int introHeight=ui::wrappedTextHeight(intro,dpi,content,44);
        panelTop=std::max(narrow?212:stacked?164:116,introY+introHeight+8);
        secondPanelTop=panelTop+(stacked?316:0);
        int below=secondPanelTop+316;
        int gregorianHeight=ui::wrappedTextHeight(gregorianText,dpi,content,27);
        int hijriHeight=ui::wrappedTextHeight(hijriText,dpi,content,27);
        int fields=below+gregorianHeight+hijriHeight+10;
        int noteTop=fields+(stacked?132:64);
        int noteHeight=ui::wrappedTextHeight(note,dpi,content,stacked?96:78);
        int height=viewport.begin(window,dpi,noteTop+noteHeight+(stacked?116:67));
        panelWidth=stacked?content:(content-24)/2;
        place(heading,24,18,150,40);
        if(narrow) {
            place(clock,24,64,content,40);place(forceWindows,24,112,content,36);
        } else {
            place(forceWindows,184,18,188,36);
            place(clock,stacked?24:width-320,stacked?62:18,stacked?content:296,40);
        }
        place(intro,24,introY,content,introHeight);
        for(int p=0;p<2;++p) {
            int x=24+(stacked?0:p*(panelWidth+24)),y=p?secondPanelTop:panelTop;
            place(kind[p],x,y,panelWidth,24);
            place(previous[p],x,y+34,68,32);place(monthTitle[p],x+72,y+34,panelWidth-130,32);place(next[p],x+panelWidth-54,y+34,54,32);
            for(int i=0;i<42;++i) {
                int left=i%7*panelWidth/7,right=(i%7+1)*panelWidth/7;
                place(cells[p*42+i],x+left,y+102+i/7*34,right-left-3,31);
            }
        }
        place(gregorianText,24,below,content,gregorianHeight);place(hijriText,24,below+gregorianHeight+3,content,hijriHeight);
        place(dateLabel,24,fields,stacked?content:panelWidth,21);place(date,24,fields+25,stacked?content:panelWidth,32);
        int timeX=stacked?24:48+panelWidth,timeY=fields+(stacked?66:0);
        place(timeLabel,timeX,timeY,stacked?content:panelWidth,21);place(time,timeX,timeY+25,stacked?content:panelWidth,32);
        place(note,24,noteTop,content,noteHeight);
        if(stacked) {
            int buttonWidth=(content-12)/2;
            place(today,24,height-101,buttonWidth,36);place(syncClock,36+buttonWidth,height-101,buttonWidth,36);
            place(apply,24,height-53,buttonWidth,36);place(close,36+buttonWidth,height-53,buttonWidth,36);
        } else {
            place(today,24,height-51,88,34);place(syncClock,124,height-51,124,34);place(apply,width-256,height-51,132,34);place(close,width-112,height-51,88,34);
        }
        RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
    }
    SYSTEMTIME selectedTime()const {
        SYSTEMTIME value{};DateTime_GetSystemtime(time,&value);auto day=civil::gregorianDate(selected);
        value.wYear=static_cast<WORD>(day.year);value.wMonth=static_cast<WORD>(day.month);value.wDay=static_cast<WORD>(day.day);value.wMilliseconds=0;
        return value;
    }
    void select(int day) {
        selected=std::max(firstAllowed,std::min(lastAllowed,day));
        months[0]=civil::gregorianDate(selected);months[1]=ummalqura::supported(selected)?ummalqura::fromDay(selected):civil::Date{1318,1,1};
        months[0].day=months[1].day=1;
        updating=true;SetWindowTextW(date,civil::iso(civil::gregorianDate(selected)).c_str());updating=false;
        refresh();
    }
    void refresh() {
        for(int p=0;p<2;++p) {
            if(p&&!ummalqura::supported(selected)) {
                SetWindowTextW(monthTitle[p],L"Outside supported range");EnableWindow(previous[p],FALSE);EnableWindow(next[p],FALSE);
                for(int i=0;i<42;++i)ShowWindow(cells[42+i],SW_HIDE);
                continue;
            }
            auto month=months[p];int start=p?ummalqura::toDay(month):civil::gregorianDay(month),count=p?ummalqura::monthDays(month.year,month.month):civil::monthDays(month.year,month.month),lead=civil::weekday(start);
            auto caption=std::wstring(civil::monthName(month.month,p!=0))+L" "+civil::number(month.year)+(p?L" AH":L"");SetWindowTextW(monthTitle[p],caption.c_str());
            EnableWindow(previous[p],start>firstAllowed);EnableWindow(next[p],start+count<=lastAllowed&&(!p||start+count<ummalqura::yearStarts().back()));
            int tab=selected>=start&&selected<start+count?selected-start+lead:std::max(0,firstAllowed-start)+lead;
            for(int i=0;i<42;++i) {
                int index=p*42+i,day=start+i-lead;bool visible=i>=lead&&i<lead+count;
                cellDays[index]=day;ShowWindow(cells[index],visible?SW_SHOW:SW_HIDE);EnableWindow(cells[index],day>=firstAllowed&&day<=lastAllowed);
                auto text=p?ummalqura::description(day)+L"; "+civil::iso(civil::gregorianDate(day)):civil::longDate(civil::gregorianDate(day))+L"; "+ummalqura::description(day);
                if(day==selected)text+=L"; selected";
                if(day==todayDay)text+=L"; today";
                SetWindowTextW(cells[index],text.c_str());
                LONG_PTR style=GetWindowLongPtrW(cells[index],GWL_STYLE);
                SetWindowLongPtrW(cells[index],GWL_STYLE,i==tab?style|WS_TABSTOP:style&~WS_TABSTOP);InvalidateRect(cells[index],nullptr,FALSE);
            }
        }
        auto greg=L"Selected: "+civil::longDate(civil::gregorianDate(selected))+L"  ("+civil::iso(civil::gregorianDate(selected))+L")";
        auto hijri=L"Hijri: "+ummalqura::description(selected);
        SetWindowTextW(gregorianText,greg.c_str());SetWindowTextW(hijriText,hijri.c_str());if(close)layout();
    }
    void focusDay(int panel){for(int i=panel*42;i<panel*42+42;++i)if(cellDays[i]==selected){SetFocus(cells[i]);break;}}
    void tick() {
        auto reading=googleClock.read();auto seconds=reading.utcMilliseconds/1000;auto now=localTaskTime(seconds);
        auto text=formattedLocalTime(now);
        if(windowText(clock)!=text)SetWindowTextW(clock,text.c_str());
        int day=civil::gregorianDay({now.wYear,now.wMonth,now.wDay});
        bool newDay=day!=todayDay;todayDay=day;
        if(pendingNow&&reading.synchronized){setNow(now);pendingNow=false;}
        else if(newDay&&followingToday)select(day);
        else if(newDay)refresh();
        static const wchar_t* weekdays[]={L"Sunday",L"Monday",L"Tuesday",L"Wednesday",L"Thursday",L"Friday",L"Saturday"};
        auto heading=L"Today: "+std::wstring(weekdays[civil::weekday(day)])+L", "+civil::longDate(civil::gregorianDate(day))+L"  |  "+ummalqura::description(day)+
            L"  |  "+utcOffsetText(utcOffsetMinutes(now,seconds))+L"\r\n";
        if(reading.syncing)heading+=reading.forceWindows?L"Syncing Windows date and time from Perch. Approve the Windows prompt if asked.":L"Checking Google time...";
        else switch(reading.computerClock.status) {
        case ComputerClockStatus::Matched:heading+=L"Windows date and time match Perch within the automatic sync tolerance.";break;
        case ComputerClockStatus::Corrected:heading+=L"Windows date and time synced to Perch.";break;
        case ComputerClockStatus::PermissionRequired:heading+=reading.forceWindows?
            L"Windows denied permission to set the date and time.":L"Windows clock differs. Choose Force sync Windows to request permission.";break;
        case ComputerClockStatus::Cancelled:heading+=L"Sync canceled. Windows date and time were left unchanged.";break;
        case ComputerClockStatus::Failed:
            if(reading.computerClock.error==ERROR_INVALID_TIME)heading+=L"Could not refresh Google time after approval. Try again.";
            else if(reading.computerClock.error==ERROR_TIME_SKEW)heading+=L"Windows time still differs from Perch. Try again.";
            else heading+=L"Windows sync failed (error "+number(reading.computerClock.error)+L"). Try again.";
            break;
        case ComputerClockStatus::NotChecked:heading+=L"Fresh Google time unavailable. Windows date and time were left unchanged.";break;
        }
        bool relayout=windowText(intro)!=heading;
        if(relayout)SetWindowTextW(intro,heading.c_str());
        std::wstring status;
        if(reading.synchronized)status=reading.error.empty()?(reading.httpsFallback?L"Google HTTPS time synchronized (lower precision than NTP).":L"Google time synchronized (time.google.com)."):L"Using last Google time; reconnect to refresh (Sync Google).";
        else status=reading.syncing?L"Connecting to Google time; showing computer time until synchronized.":L"Google time unavailable; showing computer time. Check Internet and choose Sync Google.";
        status+=L"\r\nForce sync Windows uses Perch's live clock, regardless of the selected task date.";
        status+=L"\r\nUmm al-Qura: 1900-04-30 to 2077-11-16. Dates outside this range remain Gregorian.";
        if(windowText(note)!=status){SetWindowTextW(note,status.c_str());relayout=true;}
        if(relayout&&close)layout();
        EnableWindow(syncClock,!reading.syncing);
        EnableWindow(forceWindows,!reading.syncing);
    }
    void setNow(const SYSTEMTIME& now) {
        updating=true;DateTime_SetSystemtime(time,GDT_VALID,&now);updating=false;
        followingToday=true;select(civil::gregorianDay({now.wYear,now.wMonth,now.wDay}));
    }
    void command(int id) {
        if(id>=FirstDay && id<FirstDay+84){pendingNow=followingToday=false;select(cellDays[id-FirstDay]);focusDay((id-FirstDay)/42);return;}
        switch(id) {
        case Today:{auto reading=googleClock.read();setNow(localTaskTime(reading.utcMilliseconds/1000));pendingNow=!reading.synchronized;googleClock.sync();break;}
        case SyncClock:googleClock.sync(ClockSync::Refresh);tick();break;
        case ForceWindows:googleClock.sync(ClockSync::ForceWindows);tick();break;
        case Apply:{civil::Date parsed{};if(!civil::parseISO(windowText(date),parsed)){SetFocus(date);throw std::invalid_argument("Enter a valid Gregorian date as YYYY-MM-DD, between 1971-01-01 and 2999-12-31.");}
            select(civil::gregorianDay(parsed));auto value=selectedTime();taskTimeFromLocal(value);if(onApply)onApply(value);ShowWindow(window,SW_HIDE);break;}
        case Close:ShowWindow(window,SW_HIDE);break;
        case PrevGregorian:case NextGregorian:case PrevHijri:case NextHijri:{
            followingToday=pendingNow=false;
            int p=id==PrevHijri||id==NextHijri?1:0;auto& month=months[p];month.month+=(id==PrevGregorian||id==PrevHijri)?-1:1;
            if(month.month==0){month.month=12;--month.year;}if(month.month==13){month.month=1;++month.year;}refresh();break;}
        }
    }
    void drawButton(const DRAWITEMSTRUCT& item) {
        int index=static_cast<int>(item.CtlID)-FirstDay;
        bool cell=index>=0&&index<84,chosen=cell&&cellDays[index]==selected,disabled=(item.itemState&ODS_DISABLED)!=0;
        bool primary=item.CtlID==Apply,pressed=(item.itemState&ODS_SELECTED)!=0,hot=hovered==item.hwndItem;
        COLORREF background=chosen||primary?palette.accent:pressed?palette.selected:hot?palette.hover:palette.surface;
        COLORREF foreground=chosen||primary?palette.accentText:disabled?palette.muted:palette.text;
        ui::fill(item.hDC,item.rcItem,palette.canvas);
        ui::rounded(item.hDC,item.rcItem,static_cast<float>(px(7)),background,cell&&cellDays[index]==todayDay?palette.accent:palette.line);
        auto text=cell?civil::number(index<42?civil::gregorianDate(cellDays[index]).day:ummalqura::fromDay(cellDays[index]).day):windowText(item.hwndItem);
        ui::label(item.hDC,text,item.rcItem,normal,foreground,DT_CENTER);
        if(item.itemState&ODS_FOCUS){RECT r=item.rcItem;InflateRect(&r,-px(3),-px(3));DrawFocusRect(item.hDC,&r);}
    }
    LRESULT dispatch(UINT message,WPARAM w,LPARAM l) {
        switch(message) {
        case WM_CREATE:controls();layout();return 0;
        case WM_SIZE:if(close&&w!=SIZE_MINIMIZED)layout();return 0;
        case WM_GETMINMAXINFO:ui::minimumClientSize(window,l,dpi,400,280);return 0;
        case WM_DPICHANGED:{dpi=HIWORD(w);fonts();auto r=reinterpret_cast<RECT*>(l);SetWindowPos(window,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);layout();return 0;}
        case WM_SHOWWINDOW:if(w){googleClock.sync();tick();if(!SetTimer(window,1,250,nullptr))throw std::runtime_error("Could not start the calendar clock.");}else KillTimer(window,1);return 0;
        case WM_TIMER:googleClock.sync();tick();return 0;
        case WM_COMMAND:
            if(!updating&&LOWORD(w)==DateField&&HIWORD(w)==EN_CHANGE)pendingNow=followingToday=false;
            if(!updating&&LOWORD(w)==DateField&&HIWORD(w)==EN_KILLFOCUS){civil::Date parsed{};if(civil::parseISO(windowText(date),parsed))select(civil::gregorianDay(parsed));}
            if(HIWORD(w)==BN_CLICKED)command(LOWORD(w));
            return 0;
        case WM_NOTIFY:if(!updating&&reinterpret_cast<NMHDR*>(l)->hwndFrom==time&&reinterpret_cast<NMHDR*>(l)->code==DTN_DATETIMECHANGE)pendingNow=followingToday=false;return 0;
        case WM_DRAWITEM:drawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(l));return TRUE;
        case WM_PAINT:{PAINTSTRUCT state{};HDC dc=BeginPaint(window,&state);
            const wchar_t* days[]={L"Sun",L"Mon",L"Tue",L"Wed",L"Thu",L"Fri",L"Sat"};
            for(int p=0;p<2;++p)for(int i=0;i<7;++i){
                int x=24+(stacked?0:p*(panelWidth+24))+i*panelWidth/7,y=(p?secondPanelTop:panelTop)+74-viewport.offset();
                RECT cell{px(x),px(y),px(x+panelWidth/7),px(y+26)};ui::label(dc,days[i],cell,normal,palette.muted,DT_CENTER);
            }
            EndPaint(window,&state);return 0;}
        case WM_CTLCOLOREDIT:{auto dc=reinterpret_cast<HDC>(w);SetTextColor(dc,palette.text);SetBkColor(dc,palette.surface);return reinterpret_cast<LRESULT>(surface);}
        case WM_CTLCOLORSTATIC:{auto dc=reinterpret_cast<HDC>(w);SetTextColor(dc,palette.text);SetBkColor(dc,palette.canvas);return reinterpret_cast<LRESULT>(canvas);}
        case WM_ERASEBKGND:{RECT r{};GetClientRect(window,&r);FillRect(reinterpret_cast<HDC>(w),&r,canvas);return 1;}
        case WM_SETTINGCHANGE:palette=ui::Palette{};palette.update();DeleteObject(canvas);canvas=CreateSolidBrush(palette.canvas);DeleteObject(surface);surface=CreateSolidBrush(palette.surface);RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);return 0;
        case WM_CLOSE:ShowWindow(window,SW_HIDE);return 0;
        case WM_DESTROY:KillTimer(window,1);return 0;
        case WM_NCDESTROY:SetWindowLongPtrW(window,GWLP_USERDATA,0);window=nullptr;return 0;
        }
        return DefWindowProcW(window,message,w,l);
    }
    static LRESULT CALLBACK procedure(HWND hwnd,UINT message,WPARAM w,LPARAM l) {
        auto self=reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        if(message==WM_NCCREATE){self=static_cast<Impl*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);self->window=hwnd;SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));}
        if(!self)return DefWindowProcW(hwnd,message,w,l);
        try{return self->dispatch(message,w,l);}catch(const std::exception& error){ui::showMessage(hwnd,L"Calendar",L"Could not use that date or time",fromUtf8(error.what()),true);return message==WM_CREATE?-1:0;}
    }
};
LocalCalendarWindow::LocalCalendarWindow(GoogleClock& clock):impl_(new Impl(clock)){}
LocalCalendarWindow::~LocalCalendarWindow()=default;
void LocalCalendarWindow::show(HWND owner,SYSTEMTIME initial,std::function<void(SYSTEMTIME)> apply,bool useCurrentTime) {
    if(!IsWindow(impl_->window)) {
        auto instance=reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(owner,GWLP_HINSTANCE));
        WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.lpfnWndProc=Impl::procedure;wc.hInstance=instance;wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));wc.lpszClassName=L"Perch.LocalCalendar";
        if(!RegisterClassExW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)throw std::runtime_error("Could not register the local calendar.");
        impl_->dpi=ui::windowDpi(owner);
        MONITORINFO monitor{};monitor.cbSize=sizeof(monitor);GetMonitorInfoW(MonitorFromWindow(owner,MONITOR_DEFAULTTONEAREST),&monitor);auto area=monitor.rcWork;
        int width=std::min(impl_->px(840),static_cast<int>(area.right-area.left)),height=std::min(impl_->px(766),static_cast<int>(area.bottom-area.top));
        if(!CreateWindowExW(WS_EX_CONTROLPARENT,wc.lpszClassName,L"Calendar - Perch",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN|WS_VSCROLL,area.left+(area.right-area.left-width)/2,area.top+(area.bottom-area.top-height)/2,width,height,owner,nullptr,instance,impl_.get()))throw std::runtime_error("Could not open the local calendar.");
    }
    impl_->onApply=std::move(apply);impl_->updating=true;DateTime_SetSystemtime(impl_->time,GDT_VALID,&initial);impl_->updating=false;
    impl_->select(civil::gregorianDay({initial.wYear,initial.wMonth,initial.wDay}));
    impl_->pendingNow=impl_->followingToday=useCurrentTime;
    ShowWindow(impl_->window,IsIconic(impl_->window)?SW_RESTORE:SW_SHOW);SetForegroundWindow(impl_->window);impl_->focusDay(0);
}
bool LocalCalendarWindow::translate(MSG& message) {
    if(!impl_->window||(message.hwnd!=impl_->window&&!IsChild(impl_->window,message.hwnd)))return false;
    if(message.message==WM_KEYDOWN) {
        if(message.wParam==VK_ESCAPE){ShowWindow(impl_->window,SW_HIDE);return true;}
        if(message.wParam==VK_RETURN){HWND focused=GetFocus();wchar_t name[32]{};GetClassNameW(focused,name,32);if(std::wstring(name)==L"Button"){SendMessageW(focused,BM_CLICK,0,0);return true;}}
    }
    return IsDialogMessageW(impl_->window,&message)!=FALSE;
}
}
