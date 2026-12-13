#include "stopwatch_window.h"
#include "../domain/stopwatch.h"
#include "theme.h"
#include "responsive_layout.h"
#include "message_dialog.h"
#include <commctrl.h>
#include <commdlg.h>
#include <algorithm>
#include <cstring>

#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif
#ifndef LVS_EX_DOUBLEBUFFER
#define LVS_EX_DOUBLEBUFFER 0x00010000
#endif

namespace dayapp {
namespace {
std::uint64_t monotonicMilliseconds() {
    // Dynamically resolve for compatibility with older MinGW SDK headers.
    using TickFunction = ULONGLONG (WINAPI*)();
    static TickFunction ticks=reinterpret_cast<TickFunction>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"GetTickCount64"));
    if(!ticks)throw std::runtime_error("The stopwatch requires Windows 10 or later.");
    return ticks();
}
enum { Toggle = 701, Lap, Reset, Copy, Export, Pin, Laps, Previous, Next };
constexpr int lapPageSize = 128;
}
struct StopwatchWindow::Impl {
    HWND window = nullptr, toggle = nullptr, lap = nullptr, reset = nullptr;
    HWND copy = nullptr, exportButton = nullptr, pin = nullptr, list = nullptr;
    HWND display = nullptr, detail = nullptr, stats = nullptr, hint = nullptr;
    HWND previous = nullptr, next = nullptr, pageLabel = nullptr;
    HFONT normal = nullptr, clockFont = nullptr, smallFont = nullptr;
    HBRUSH canvas = nullptr;
    ui::Palette palette;
    Stopwatch clock;
    bool pinned = false;
    int dpi = 96, page = 0;
    std::wstring lastDisplay, lastDetail;

    ~Impl() {
        if (IsWindow(window)) DestroyWindow(window);
        for (HFONT f : {normal,clockFont,smallFont}) if(f) DeleteObject(f);
        if(canvas) DeleteObject(canvas);
    }
    ui::ResponsiveLayout viewport;
    int px(int n) const { return MulDiv(n,dpi,96); }
    HWND control(const wchar_t* kind,const wchar_t* name,int id,DWORD style) {
        HWND result=CreateWindowExW(0,kind,name,WS_CHILD|WS_VISIBLE|style,0,0,0,0,
            window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),nullptr,nullptr);
        if(!result) throw std::runtime_error("Could not create a stopwatch control.");
        return result;
    }
    void fonts() {
        for(HFONT f:{normal,clockFont,smallFont}) if(f) DeleteObject(f);
        auto make=[&](int size,int weight,const wchar_t* face) {
            return CreateFontW(-px(size),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,face);
        };
        normal=make(15,FW_NORMAL,L"Segoe UI"); smallFont=make(12,FW_NORMAL,L"Segoe UI");
        clockFont=make(38,FW_SEMIBOLD,L"Consolas");
        for(HWND c:{toggle,lap,reset,copy,exportButton,pin,list,detail,stats,previous,next,pageLabel})
            SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(normal),TRUE);
        SendMessageW(display,WM_SETFONT,reinterpret_cast<WPARAM>(clockFont),TRUE);
        SendMessageW(hint,WM_SETFONT,reinterpret_cast<WPARAM>(smallFont),TRUE);
    }
    void theme() {
        palette=ui::Palette{}; palette.update();
        if(canvas) DeleteObject(canvas);
        canvas=CreateSolidBrush(palette.canvas);
        ListView_SetBkColor(list,palette.surface);
        ListView_SetTextBkColor(list,palette.surface);
        ListView_SetTextColor(list,palette.text);
        RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
    }
    void controls() {
        auto button=[&](const wchar_t* name,int id){ return control(L"BUTTON",name,id,WS_TABSTOP|BS_OWNERDRAW); };
        display=control(L"STATIC",L"00:00:00.00",0,SS_CENTER);
        detail=control(L"STATIC",L"Ready  /  Current lap  00:00:00.00",0,SS_CENTER);
        toggle=button(L"Start",Toggle); lap=button(L"Lap",Lap); reset=button(L"Reset",Reset);
        pin=button(L"Keep on top: Off",Pin);
        stats=control(L"STATIC",L"No laps yet. Start the stopwatch, then record a lap.",0,SS_CENTER);
        list=control(WC_LISTVIEWW,L"Recorded stopwatch laps",Laps,WS_TABSTOP|WS_BORDER|LVS_REPORT|LVS_OWNERDATA|LVS_SINGLESEL|LVS_SHOWSELALWAYS);
        ListView_SetExtendedListViewStyle(list,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER);
        const wchar_t* names[]={L"Lap",L"Lap time",L"Split / total",L"Mark"};
        for(int i=0;i<4;++i) {
            LVCOLUMNW column{}; column.mask=LVCF_TEXT|LVCF_WIDTH; column.cx=px(120);
            column.pszText=const_cast<wchar_t*>(names[i]); ListView_InsertColumn(list,i,&column);
        }
        previous=button(L"Previous",Previous); next=button(L"Next",Next);
        pageLabel=control(L"STATIC",L"",0,SS_CENTER);
        copy=button(L"Copy results",Copy); exportButton=button(L"Export CSV",Export);
        hint=control(L"STATIC",L"Space: start/pause   L: lap   R: reset   Ctrl+C: copy   Ctrl+E: export\r\nEsc: hide (keeps running). Closing Perch ends this session.",0,SS_CENTER);
        fonts(); theme(); updateLaps(); update();viewport.attach(window,[this]{layout();});
    }
    void layout() {
        RECT client{}; GetClientRect(window,&client);
        int w=MulDiv(client.right,96,dpi),content=w-48;
        int h=viewport.begin(window,dpi,650);
        auto place=[&](HWND c,int x,int y,int width,int height){viewport.place(c,x,y,width,height);};
        place(display,24,25,content,70); place(detail,24,100,content,48);
        int buttonWidth=(content-24)/3;
        place(toggle,24,160,buttonWidth,44);place(lap,36+buttonWidth,160,buttonWidth,44);place(reset,48+2*buttonWidth,160,buttonWidth,44);
        place(pin,w-198,217,174,32);place(stats,24,261,content,68);
        place(list,24,341,content,h-519);
        int available=px(content)-GetSystemMetrics(SM_CXVSCROLL)-4;
        // Keep full time strings readable; the native list scrolls horizontally on narrow windows.
        ListView_SetColumnWidth(list,0,std::max(px(48),available*14/100));
        ListView_SetColumnWidth(list,1,std::max(px(118),available*31/100));
        ListView_SetColumnWidth(list,2,std::max(px(118),available*31/100));
        ListView_SetColumnWidth(list,3,std::max(px(78),available*24/100));
        place(previous,24,h-166,90,30);place(pageLabel,118,h-166,content-188,30);place(next,w-114,h-166,90,30);
        place(copy,24,h-122,(content-12)/2,36);place(exportButton,30+content/2,h-122,(content-12)/2,36);
        place(hint,24,h-74,content,62);
        RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
    }
    void update() {
        auto now=monotonicMilliseconds(); auto elapsed=clock.elapsed(now);
        std::wstring text=stopwatchTime(elapsed);
        if(text!=lastDisplay) { SetWindowTextW(display,text.c_str()); lastDisplay=text; }
        text=(clock.running()?L"Running":elapsed?L"Paused":L"Ready")+std::wstring(L"  /  Current lap  ")+stopwatchTime(clock.currentLap(now));
        if(text!=lastDetail) { SetWindowTextW(detail,text.c_str()); lastDetail=text; }
        const wchar_t* action=clock.running()?L"Pause":elapsed?L"Resume":L"Start";
        if(windowText(toggle)!=action)SetWindowTextW(toggle,action);
        auto enable=[](HWND c,bool enabled){if((IsWindowEnabled(c)!=FALSE)!=enabled)EnableWindow(c,enabled);};
        enable(lap,clock.running()&&clock.splits().size()<Stopwatch::maxLaps);
        enable(reset,elapsed>0||clock.running());
        enable(copy,elapsed>0||!clock.splits().empty()); enable(exportButton,elapsed>0||!clock.splits().empty());
    }
    std::pair<std::size_t,std::size_t> extremes() const {
        std::size_t fastest=0,slowest=0;
        for(std::size_t i=1;i<clock.splits().size();++i) {
            if(clock.lapTime(i)<clock.lapTime(fastest))fastest=i;
            if(clock.lapTime(i)>clock.lapTime(slowest))slowest=i;
        }
        return {fastest,slowest};
    }
    void updateLaps() {
        int count=static_cast<int>(clock.splits().size());
        page=std::max(0,std::min(page,std::max(0,(count-1)/lapPageSize)));
        ListView_SetItemCountEx(list,std::min(lapPageSize,count-page*lapPageSize),LVSICF_NOSCROLL);
        InvalidateRect(list,nullptr,TRUE);
        EnableWindow(previous,page>0); EnableWindow(next,(page+1)*lapPageSize<count);
        std::wstring pageText=count?number(count)+(count==1?L" lap  /  Page ":L" laps  /  Page ")+number(page+1)+L" of "+number((count+lapPageSize-1)/lapPageSize):L"No recorded laps";
        SetWindowTextW(pageLabel,pageText.c_str());
        std::wstring summary=L"No laps yet. Start the stopwatch, then record a lap.";
        if(count) {
            auto best=extremes();
            summary=L"Best  "+stopwatchTime(clock.lapTime(best.first))+L"   /   Slowest  "+stopwatchTime(clock.lapTime(best.second))+
                L"   /   Average  "+stopwatchTime(clock.splits().back()/count);
            if(count==static_cast<int>(Stopwatch::maxLaps)) summary=L"1,000-lap limit reached. Copy or export before resetting.";
        }
        SetWindowTextW(stats,summary.c_str());
    }
    std::wstring report(wchar_t separator) const {
        std::wstring sep(1,separator);
        std::wstring output=L"Stopwatch"+sep+(clock.running()?L"Running":L"Paused")+L"\r\nElapsed"+sep+stopwatchTime(clock.elapsed(monotonicMilliseconds()))+
            L"\r\nLap"+sep+L"Lap time"+sep+L"Split / total\r\n";
        for(std::size_t i=0;i<clock.splits().size();++i)
            output+=number(i+1)+sep+stopwatchTime(clock.lapTime(i))+sep+stopwatchTime(clock.splits()[i])+L"\r\n";
        if(!clock.splits().empty()) {
            auto best=extremes();
            output+=L"Best lap"+sep+number(best.first+1)+sep+stopwatchTime(clock.lapTime(best.first))+L"\r\n";
            output+=L"Slowest lap"+sep+number(best.second+1)+sep+stopwatchTime(clock.lapTime(best.second))+L"\r\n";
            output+=L"Average lap"+sep+stopwatchTime(clock.splits().back()/clock.splits().size())+L"\r\n";
        }
        return output;
    }
    void copyResults() {
        std::wstring text=report(L'\t');
        HGLOBAL memory=GlobalAlloc(GMEM_MOVEABLE,(text.size()+1)*sizeof(wchar_t));
        if(!memory) throw std::runtime_error("Could not allocate clipboard text.");
        void* data=GlobalLock(memory);
        if(!data){GlobalFree(memory);throw std::runtime_error("Could not prepare clipboard text.");}
        std::memcpy(data,text.c_str(),(text.size()+1)*sizeof(wchar_t));GlobalUnlock(memory);
        if(!OpenClipboard(window)){GlobalFree(memory);throw std::runtime_error("Clipboard is busy. Try Copy again.");}
        bool ok=EmptyClipboard()&&SetClipboardData(CF_UNICODETEXT,memory);
        CloseClipboard();
        if(!ok){GlobalFree(memory);throw std::runtime_error("Could not copy results.");}
    }
    void exportResults() {
        // Snapshot before the modal dialog; timing continues while choosing a file.
        std::wstring text=report(L','); wchar_t filename[32768]=L"Perch-stopwatch.csv";
        OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=window;
        dialog.lpstrFilter=L"CSV files (*.csv)\0*.csv\0All files\0*.*\0";dialog.lpstrFile=filename;
        dialog.nMaxFile=32768;dialog.lpstrDefExt=L"csv";
        dialog.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
        if(!GetSaveFileNameW(&dialog)) {
            if(CommDlgExtendedError()) throw std::runtime_error("Could not open the CSV save dialog.");
            return;
        }
        int length=WideCharToMultiByte(CP_UTF8,0,text.data(),static_cast<int>(text.size()),nullptr,0,nullptr,nullptr);
        std::string bytes(length,'\0');WideCharToMultiByte(CP_UTF8,0,text.data(),static_cast<int>(text.size()),&bytes[0],length,nullptr,nullptr);
        HANDLE file=CreateFileW(filename,GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE) throw std::runtime_error("Could not save CSV. Choose a writable file.");
        DWORD written=0;bool ok=WriteFile(file,bytes.data(),static_cast<DWORD>(bytes.size()),&written,nullptr)&&written==bytes.size();
        bool closed=CloseHandle(file)!=FALSE;
        if(!ok||!closed)throw std::runtime_error("Could not finish saving CSV. Check the destination drive.");
    }
    void command(int id) {
        switch(id) {
        case Toggle:
            if(clock.running()) { clock.pause(monotonicMilliseconds());KillTimer(window,1); }
            else { if(!SetTimer(window,1,30,nullptr))throw std::runtime_error("Could not start the stopwatch timer.");clock.start(monotonicMilliseconds()); }
            break;
        case Lap:
            if(clock.lap(monotonicMilliseconds())){page=static_cast<int>((clock.splits().size()-1)/lapPageSize);updateLaps();ListView_EnsureVisible(list,static_cast<int>((clock.splits().size()-1)%lapPageSize),FALSE);} break;
        case Reset:
            if(clock.elapsed(monotonicMilliseconds())||clock.running()) {
                if(!ui::confirmMessage(window,L"Reset stopwatch",L"Reset this session?",L"Reset elapsed time and clear every lap? Copy or export first to keep your results.",L"Reset stopwatch"))return;
                clock.reset();KillTimer(window,1);page=0;updateLaps();
            } break;
        case Copy:copyResults();break;
        case Export:exportResults();break;
        case Pin:pinned=!pinned;SetWindowPos(window,pinned?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
            SetWindowTextW(pin,pinned?L"Keep on top: On":L"Keep on top: Off");break;
        case Previous:if(page>0)--page;updateLaps();break;
        case Next:if((page+1)*lapPageSize<static_cast<int>(clock.splits().size()))++page;updateLaps();break;
        }
        update();
    }
    void drawButton(const DRAWITEMSTRUCT& item) {
        bool primary=item.CtlID==Toggle,disabled=(item.itemState&ODS_DISABLED)!=0,pressed=(item.itemState&ODS_SELECTED)!=0;
        COLORREF background=disabled?palette.disabledSurface:primary?pressed?palette.accentPressed:palette.accent:pressed?palette.selected:palette.surface;
        COLORREF foreground=disabled?palette.muted:primary?palette.accentText:palette.text;
        ui::fill(item.hDC,item.rcItem,palette.canvas);
        ui::rounded(item.hDC,item.rcItem,static_cast<float>(px(9)),background,primary?background:palette.line);
        ui::label(item.hDC,windowText(item.hwndItem),item.rcItem,normal,foreground,DT_CENTER);
        if(item.itemState&ODS_FOCUS){RECT r=item.rcItem;InflateRect(&r,-px(4),-px(4));DrawFocusRect(item.hDC,&r);}
    }
    LRESULT dispatch(UINT message,WPARAM w,LPARAM l) {
        switch(message) {
        case WM_CREATE:{dpi=ui::windowDpi(window);controls();layout();return 0;}
        case WM_SIZE:if(list&&w!=SIZE_MINIMIZED)layout();return 0;
        case WM_GETMINMAXINFO:ui::minimumClientSize(window,l,dpi,400,280);return 0;
        case WM_DPICHANGED:{dpi=HIWORD(w);fonts();auto r=reinterpret_cast<RECT*>(l);SetWindowPos(window,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);layout();return 0;}
        case WM_SETTINGCHANGE:theme();return 0;
        case WM_TIMER:if(w==1&&!IsIconic(window)&&IsWindowVisible(window))update();return 0;
        case WM_COMMAND:if(HIWORD(w)==BN_CLICKED)command(LOWORD(w));return 0;
        case WM_NOTIFY:{
            auto header=reinterpret_cast<NMHDR*>(l);
            if(header->hwndFrom==list&&header->code==LVN_GETDISPINFOW){
                auto info=reinterpret_cast<NMLVDISPINFOW*>(l);auto index=static_cast<std::size_t>(page*lapPageSize+info->item.iItem);
                if((info->item.mask&LVIF_TEXT)&&index<clock.splits().size()&&info->item.pszText&&info->item.cchTextMax>0){
                    std::wstring text;
                    switch(info->item.iSubItem){
                    case 0:text=number(index+1);break;case 1:text=stopwatchTime(clock.lapTime(index));break;
                    case 2:text=stopwatchTime(clock.splits()[index]);break;
                    case 3:if(clock.splits().size()>1){auto best=extremes();if(index==best.first)text=L"Best";if(index==best.second)text+=text.empty()?L"Slowest":L" / Slowest";}break;
                    }
                    lstrcpynW(info->item.pszText,text.c_str(),info->item.cchTextMax);
                }
            }return 0;}
        case WM_DRAWITEM:drawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(l));return TRUE;
        case WM_CTLCOLORSTATIC:{auto dc=reinterpret_cast<HDC>(w);SetTextColor(dc,reinterpret_cast<HWND>(l)==display?palette.text:palette.muted);SetBkColor(dc,palette.canvas);return reinterpret_cast<LRESULT>(canvas);}
        case WM_ERASEBKGND:{RECT r{};GetClientRect(window,&r);FillRect(reinterpret_cast<HDC>(w),&r,canvas);return 1;}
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
        try{return self->dispatch(message,w,l);}
        catch(const std::exception& error){ui::showMessage(hwnd,L"Stopwatch",L"Could not finish that action",fromUtf8(error.what()),true);return message==WM_CREATE?-1:0;}
    }
};
StopwatchWindow::StopwatchWindow():impl_(new Impl){}
StopwatchWindow::~StopwatchWindow()=default;
void StopwatchWindow::show(HWND owner) {
    if(!IsWindow(impl_->window)) {
        HINSTANCE instance=reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(owner,GWLP_HINSTANCE));
        WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.lpfnWndProc=Impl::procedure;wc.hInstance=instance;
        wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));wc.lpszClassName=L"Perch.Stopwatch";
        if(!RegisterClassExW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)throw std::runtime_error("Could not register the stopwatch window.");
        impl_->dpi=ui::windowDpi(owner);
        RECT work=ui::monitorWorkArea(owner);
        int width=std::min(impl_->px(720),static_cast<int>(work.right-work.left));
        int height=std::min(impl_->px(760),static_cast<int>(work.bottom-work.top));
        if(!CreateWindowExW(WS_EX_CONTROLPARENT,wc.lpszClassName,L"Stopwatch - Perch",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN|WS_VSCROLL,
            work.left+(work.right-work.left-width)/2,work.top+(work.bottom-work.top-height)/2,width,height,nullptr,nullptr,instance,impl_.get()))
            throw std::runtime_error("Could not open the stopwatch.");
    }
    ShowWindow(impl_->window,IsIconic(impl_->window)?SW_RESTORE:SW_SHOW);
    impl_->update(); SetForegroundWindow(impl_->window); SetFocus(impl_->toggle);
}
bool StopwatchWindow::translate(MSG& message) {
    HWND window=impl_->window;
    if(!window||(message.hwnd!=window&&!IsChild(window,message.hwnd)))return false;
    if(message.message==WM_KEYDOWN) {
        bool ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0,alt=(GetKeyState(VK_MENU)&0x8000)!=0;
        int action=0;
        if(message.wParam==VK_ESCAPE){ShowWindow(window,SW_HIDE);return true;}
        if(!alt){
            if(!ctrl&&message.wParam==VK_SPACE)action=Toggle;
            if(!ctrl&&message.wParam=='L')action=Lap;
            if(!ctrl&&message.wParam=='R')action=Reset;
            if(ctrl&&message.wParam=='C')action=Copy;
            if(ctrl&&message.wParam=='E')action=Export;
        }
        if(action){if(!(message.lParam&(1L<<30)))SendMessageW(window,WM_COMMAND,MAKEWPARAM(action,BN_CLICKED),0);return true;}
    }
    return IsDialogMessageW(window,&message)!=FALSE;
}
bool StopwatchWindow::running() const {return impl_->clock.running();}
bool StopwatchWindow::hidden() const {return !impl_->window||!IsWindowVisible(impl_->window)||IsIconic(impl_->window);}
std::uint64_t StopwatchWindow::elapsed() const {return impl_->clock.elapsed(monotonicMilliseconds());}
}
