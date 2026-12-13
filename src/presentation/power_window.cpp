#include "power_window.h"
#include "../platform/power_control.h"
#include "../platform/task_time.h"
#include "theme.h"
#include "responsive_layout.h"
#include <commctrl.h>
#include <algorithm>

#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif

namespace dayapp {
namespace { enum { Action=801, Date, Time, Schedule, CancelSchedule }; }
struct PowerWindow::Impl {
    HWND window=nullptr, heading=nullptr, intro=nullptr, actionLabel=nullptr, action=nullptr;
    HWND dateLabel=nullptr, date=nullptr, timeLabel=nullptr, time=nullptr;
    HWND scheduleButton=nullptr, cancelButton=nullptr, status=nullptr, hint=nullptr;
    HFONT normal=nullptr, title=nullptr, smallFont=nullptr;
    HBRUSH canvas=nullptr, surface=nullptr;
    ui::Palette palette;
    WindowsPowerGateway gateway;
    PowerSchedule schedule{gateway};
    int dpi=96;
    bool error=false;
    std::wstring statusValue=L"No power action scheduled.";
    ~Impl() {
        if(IsWindow(window))DestroyWindow(window);
        for(HFONT font:{normal,title,smallFont})if(font)DeleteObject(font);
        if(canvas)DeleteObject(canvas);
        if(surface)DeleteObject(surface);
    }
    ui::ResponsiveLayout viewport;
    int px(int n) const { return MulDiv(n,dpi,96); }
    HWND control(const wchar_t* kind,const wchar_t* text,int id,DWORD style=0) {
        HWND result=CreateWindowExW(0,kind,text,WS_CHILD|WS_VISIBLE|style,0,0,0,0,
            window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),nullptr,nullptr);
        if(!result)throw std::runtime_error("Could not create a power schedule control.");
        return result;
    }
    void fonts() {
        for(HFONT font:{normal,title,smallFont})if(font)DeleteObject(font);
        auto make=[&](int size,int weight) { return CreateFontW(-px(size),0,0,0,weight,FALSE,FALSE,FALSE,
            DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI"); };
        normal=make(15,FW_NORMAL);title=make(29,FW_SEMIBOLD);smallFont=make(13,FW_NORMAL);
        for(HWND c:{intro,actionLabel,action,dateLabel,date,timeLabel,time,scheduleButton,cancelButton,status})
            SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(normal),TRUE);
        SendMessageW(heading,WM_SETFONT,reinterpret_cast<WPARAM>(title),TRUE);
        SendMessageW(hint,WM_SETFONT,reinterpret_cast<WPARAM>(smallFont),TRUE);
    }
    void theme() {
        palette=ui::Palette{};palette.update();
        if(canvas)DeleteObject(canvas);
        if(surface)DeleteObject(surface);
        canvas=CreateSolidBrush(palette.canvas);surface=CreateSolidBrush(palette.surface);
        RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
    }
    void controls() {
        heading=control(L"STATIC",L"Power schedule",0);
        intro=control(L"STATIC",L"Choose when this computer shuts down or restarts.",0);
        actionLabel=control(L"STATIC",L"&Action",0);
        action=control(L"COMBOBOX",L"Power action",Action,WS_TABSTOP|CBS_DROPDOWNLIST);
        SendMessageW(action,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"Shut down"));
        SendMessageW(action,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"Restart"));
        SendMessageW(action,CB_SETCURSEL,0,0);
        dateLabel=control(L"STATIC",L"&Date",0);
        date=control(DATETIMEPICK_CLASSW,L"Power schedule date",Date,WS_TABSTOP|DTS_SHORTDATEFORMAT);
        SYSTEMTIME range[2]{};range[0].wYear=1971;range[0].wMonth=1;range[0].wDay=1;
        range[1].wYear=2999;range[1].wMonth=12;range[1].wDay=31;
        DateTime_SetRange(date,GDTR_MIN|GDTR_MAX,range);
        timeLabel=control(L"STATIC",L"&Time (24-hour)",0);
        time=control(DATETIMEPICK_CLASSW,L"Power schedule time",Time,WS_TABSTOP|DTS_TIMEFORMAT|DTS_UPDOWN);
        SendMessageA(time,DTM_SETFORMATA,0,reinterpret_cast<LPARAM>("HH:mm"));
        auto initial=localTaskTime(currentTime()+3600);
        DateTime_SetSystemtime(date,GDT_VALID,&initial);DateTime_SetSystemtime(time,GDT_VALID,&initial);
        scheduleButton=control(L"BUTTON",L"Schedule shutdown",Schedule,WS_TABSTOP|BS_OWNERDRAW);
        cancelButton=control(L"BUTTON",L"Cancel schedule",CancelSchedule,WS_TABSTOP|BS_OWNERDRAW);
        status=control(L"STATIC",statusValue.c_str(),0);
        hint=control(L"STATIC",L"Windows local time. Perch must stay running; closing it to the tray is fine.\r\n"
            L"Hiding this window keeps the schedule. Exiting Perch cancels it.\r\n"
            L"Missed times are skipped. Save your work before the chosen time.\r\n"
            L"Applications close forcibly at the chosen time, without a warning.",0);
        fonts();theme();update();viewport.attach(window,[this]{layout();});
    }
    void layout() {
        RECT r{};GetClientRect(window,&r);int w=MulDiv(r.right,96,dpi),content=w-48;
        bool narrow=content<460;
        int hintHeight=ui::wrappedTextHeight(hint,dpi,content,narrow?122:94);
        viewport.begin(window,dpi,(narrow?590:462)+hintHeight+16);
        auto place=[&](HWND c,int x,int y,int width,int height) { viewport.place(c,x,y,width,height); };
        place(heading,24,24,content,42);place(intro,24,78,content,48);
        place(actionLabel,24,140,content,22);place(action,24,168,content,180);
        int dateWidth=narrow?content:(content-20)*3/5;
        place(dateLabel,24,222,dateWidth,22);place(date,24,250,dateWidth,32);
        int timeX=narrow?24:44+dateWidth,timeY=narrow?300:222;
        place(timeLabel,timeX,timeY,narrow?content:content-dateWidth-20,22);
        place(time,timeX,timeY+28,narrow?content:content-dateWidth-20,32);
        int top=narrow?382:310;
        if(narrow) {
            place(scheduleButton,24,top,content,44);place(cancelButton,24,top+56,content,44);
        } else {
            place(scheduleButton,24,top,(content-12)/2,44);
            place(cancelButton,30+content/2,top,(content-12)/2,44);
        }
        int statusY=top+(narrow?120:64);
        place(status,24,statusY,content,76);place(hint,24,statusY+88,content,hintHeight);
        RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
    }
    void setStatus(const std::wstring& value,bool failed=false) {
        if(value==statusValue&&failed==error)return;
        statusValue=value;error=failed;
        SetWindowTextW(status,value.c_str());InvalidateRect(status,nullptr,TRUE);
    }
    void update() {
        bool active=schedule.active();
        auto enable=[](HWND c,bool enabled) { if((IsWindowEnabled(c)!=FALSE)!=enabled)EnableWindow(c,enabled); };
        for(HWND c:{action,date,time,scheduleButton})enable(c,!active);
        enable(cancelButton,active);
        bool restart=SendMessageW(action,CB_GETCURSEL,0,0)==1;
        const wchar_t* text=restart?L"Schedule restart":L"Schedule shutdown";
        if(windowText(scheduleButton)!=text)SetWindowTextW(scheduleButton,text);
        if(active&&!error) {
            std::wstring summary=(schedule.action()==PowerAction::Restart?L"Restart scheduled for ":L"Shutdown scheduled for ")+formattedTaskTime(schedule.due());
            summary+=L"\r\nYou can cancel this schedule at any time before it starts.";
            setStatus(summary);
        }
    }
    void cancel() {
        schedule.cancel();KillTimer(window,1);setStatus(L"Schedule canceled. No power action is pending.");update();
    }
    void command(int id) {
        if(id==CancelSchedule) { cancel();SetFocus(scheduleButton);return; }
        if(id!=Schedule||schedule.active())return;
        SYSTEMTIME day{},clock{};
        if(DateTime_GetSystemtime(date,&day)!=GDT_VALID||DateTime_GetSystemtime(time,&clock)!=GDT_VALID)
            throw std::invalid_argument("Choose a valid date and time.");
        day.wHour=clock.wHour;day.wMinute=clock.wMinute;day.wSecond=0;
        auto due=taskTimeFromLocal(day);
        if(!SetTimer(window,1,250,nullptr))throw std::runtime_error("Could not start the scheduler. Try again.");
        try { schedule.schedule(SendMessageW(action,CB_GETCURSEL,0,0)==1?PowerAction::Restart:PowerAction::Shutdown,due,currentTime()); }
        catch(...) { KillTimer(window,1);throw; }
        setStatus(L"");
        update();SetFocus(cancelButton);
    }
    void tick() {
        auto result=schedule.tick(currentTime(),GetTickCount());
        if(result==PowerTick::Missed) {
            KillTimer(window,1);setStatus(L"Scheduled time was missed. No power action was started.\r\nChoose a new future date and time.");
        }
        else if(result==PowerTick::HandedToWindows) {
            KillTimer(window,1);setStatus(L"Power action requested. Windows is closing applications forcibly.");
        }
        update();
    }
    void drawButton(const DRAWITEMSTRUCT& item) {
        bool primary=item.CtlID==Schedule,disabled=(item.itemState&ODS_DISABLED)!=0,pressed=(item.itemState&ODS_SELECTED)!=0;
        COLORREF bg=disabled?palette.disabledSurface:primary?pressed?palette.accentPressed:palette.accent:pressed?palette.selected:palette.surface;
        COLORREF fg=disabled?palette.muted:primary?palette.accentText:palette.text;
        ui::fill(item.hDC,item.rcItem,palette.canvas);
        ui::rounded(item.hDC,item.rcItem,static_cast<float>(px(9)),bg,primary?bg:palette.line);
        ui::label(item.hDC,windowText(item.hwndItem),item.rcItem,normal,fg,DT_CENTER);
        if(item.itemState&ODS_FOCUS) { RECT r=item.rcItem;InflateRect(&r,-px(4),-px(4));DrawFocusRect(item.hDC,&r); }
    }
    LRESULT dispatch(UINT message,WPARAM w,LPARAM l) {
        switch(message) {
        case WM_CREATE:controls();layout();return 0;
        case WM_SIZE:if(hint&&w!=SIZE_MINIMIZED)layout();return 0;
        case WM_GETMINMAXINFO:ui::minimumClientSize(window,l,dpi,400,280);return 0;
        case WM_DPICHANGED:{dpi=HIWORD(w);fonts();auto r=reinterpret_cast<RECT*>(l);SetWindowPos(window,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);layout();return 0;}
        case WM_SETTINGCHANGE:case WM_THEMECHANGED:theme();return 0;
        case WM_COMMAND:
            if(HIWORD(w)==BN_CLICKED)command(LOWORD(w));
            else if(LOWORD(w)==Action&&HIWORD(w)==CBN_SELCHANGE)update();
            return 0;
        case WM_TIMER:if(w==1)tick();return 0;
        case WM_POWERBROADCAST:
            if(w==PBT_APMSUSPEND&&schedule.countingDown())cancel();
            return TRUE;
        case WM_DRAWITEM:drawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(l));return TRUE;
        case WM_CTLCOLORSTATIC:{auto dc=reinterpret_cast<HDC>(w);auto c=reinterpret_cast<HWND>(l);
            SetTextColor(dc,c==status&&error?palette.danger:c==heading||c==status?palette.text:palette.muted);
            SetBkColor(dc,palette.canvas);return reinterpret_cast<LRESULT>(canvas);}
        case WM_CTLCOLORLISTBOX:{auto dc=reinterpret_cast<HDC>(w);SetTextColor(dc,palette.text);SetBkColor(dc,palette.surface);return reinterpret_cast<LRESULT>(surface);}
        case WM_ERASEBKGND:{RECT r{};GetClientRect(window,&r);FillRect(reinterpret_cast<HDC>(w),&r,canvas);return 1;}
        case WM_CLOSE:ShowWindow(window,SW_HIDE);return 0;
        case WM_DESTROY:KillTimer(window,1);return 0;
        case WM_NCDESTROY:SetWindowLongPtrW(window,GWLP_USERDATA,0);window=nullptr;return 0;
        }
        return DefWindowProcW(window,message,w,l);
    }
    static LRESULT CALLBACK procedure(HWND hwnd,UINT message,WPARAM w,LPARAM l) {
        auto self=reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        if(message==WM_NCCREATE) { self=static_cast<Impl*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);self->window=hwnd;SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self)); }
        if(!self)return DefWindowProcW(hwnd,message,w,l);
        try { return self->dispatch(message,w,l); }
        catch(const std::exception& e) {
            if(!self->schedule.active())KillTimer(hwnd,1);
            self->update();self->setStatus(fromUtf8(e.what()),true);
            return message==WM_CREATE?-1:0;
        }
    }
};
PowerWindow::PowerWindow():impl_(new Impl){}
PowerWindow::~PowerWindow()=default;
void PowerWindow::show(HWND owner) {
    if(!IsWindow(impl_->window)) {
        auto instance=reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(owner,GWLP_HINSTANCE));
        WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.lpfnWndProc=Impl::procedure;wc.hInstance=instance;
        wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));wc.lpszClassName=L"Perch.PowerSchedule";
        if(!RegisterClassExW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)throw std::runtime_error("Could not register the power scheduler.");
        impl_->dpi=ui::windowDpi(owner);
        RECT work=ui::monitorWorkArea(owner);
        int width=std::min(impl_->px(640),static_cast<int>(work.right-work.left));
        int height=std::min(impl_->px(600),static_cast<int>(work.bottom-work.top));
        if(!CreateWindowExW(WS_EX_CONTROLPARENT,wc.lpszClassName,L"Power schedule - Perch",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN|WS_VSCROLL,
            work.left+(work.right-work.left-width)/2,work.top+(work.bottom-work.top-height)/2,width,height,nullptr,nullptr,instance,impl_.get()))
            throw std::runtime_error("Could not open the power scheduler.");
    }
    ShowWindow(impl_->window,IsIconic(impl_->window)?SW_RESTORE:SW_SHOW);
    impl_->update();SetForegroundWindow(impl_->window);SetFocus(impl_->schedule.active()?impl_->cancelButton:impl_->action);
}
bool PowerWindow::translate(MSG& message) {
    HWND window=impl_->window;
    if(!window||(message.hwnd!=window&&!IsChild(window,message.hwnd)))return false;
    if(message.message==WM_KEYDOWN&&message.wParam==VK_ESCAPE) { ShowWindow(window,SW_HIDE);return true; }
    return IsDialogMessageW(window,&message)!=FALSE;
}
void PowerWindow::cancelForExit() { if(impl_->schedule.active())impl_->cancel(); }
bool PowerWindow::scheduled() const {return impl_->schedule.active();}
bool PowerWindow::restart() const {return impl_->schedule.action()==PowerAction::Restart;}
std::int64_t PowerWindow::due() const {return impl_->schedule.due();}
}
