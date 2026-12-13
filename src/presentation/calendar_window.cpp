#include "calendar_window.h"
#include "theme.h"
#include "tool_panel.h"
#include "message_dialog.h"
#include "../infrastructure/calendar_json.h"
#include <commdlg.h>
#include <shellapi.h>
#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif

namespace dayapp {
namespace {
enum {Load=701,Connect,Enabled,Sync,Disconnect,CancelConnect,Help,Close};
std::string readClientFile(const std::wstring& path) {
    struct File {HANDLE value=INVALID_HANDLE_VALUE;~File(){if(value!=INVALID_HANDLE_VALUE)CloseHandle(value);}} file;
    file.value=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file.value==INVALID_HANDLE_VALUE)throw std::runtime_error("Could not read the Google client file.");
    LARGE_INTEGER size{};if(!GetFileSizeEx(file.value,&size)||size.QuadPart<=0||size.QuadPart>65536)throw std::runtime_error("Choose a Google Desktop OAuth JSON file smaller than 64 KiB.");
    std::string text(static_cast<std::size_t>(size.QuadPart),'\0');DWORD read=0;
    if(!ReadFile(file.value,&text[0],static_cast<DWORD>(text.size()),&read,nullptr)||read!=text.size())throw std::runtime_error("Could not finish reading the client file.");
    if(text.compare(0,3,"\xef\xbb\xbf")==0)text.erase(0,3);
    return text;
}
}
struct CalendarWindow::Impl {
    CalendarSyncService& service;
    HWND window=nullptr,intro=nullptr,client=nullptr,status=nullptr,load=nullptr,connect=nullptr,enabled=nullptr,sync=nullptr,disconnect=nullptr,cancel=nullptr,help=nullptr,close=nullptr,note=nullptr;
    HFONT normal=nullptr;HBRUSH canvas=nullptr;ui::Palette palette;int dpi=96;
    explicit Impl(CalendarSyncService& s):service(s){palette.update();}
    ~Impl(){if(IsWindow(window))DestroyWindow(window);if(normal)DeleteObject(normal);if(canvas)DeleteObject(canvas);}
    ui::ResponsiveLayout viewport;
    int px(int n)const{return MulDiv(n,dpi,96);}
    void fonts() {
        if(normal)DeleteObject(normal);
        normal=CreateFontW(-px(14),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        for(HWND control:{intro,client,status,load,connect,enabled,sync,disconnect,cancel,help,close,note})if(control)SendMessageW(control,WM_SETFONT,reinterpret_cast<WPARAM>(normal),TRUE);
    }
    HWND label(const wchar_t* text,DWORD extra=0) {return CreateWindowExW(0,L"STATIC",text,WS_CHILD|WS_VISIBLE|extra,0,0,0,0,window,nullptr,nullptr,nullptr);}
    HWND button(const wchar_t* text,int id) {return CreateWindowExW(0,L"BUTTON",text,WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,0,0,0,0,window,reinterpret_cast<HMENU>(id),nullptr,nullptr);}
    void controls() {
        intro=label(L"Publish task reminders to a separate Perch calendar. Your task time becomes the event time; the reminder keeps its lead time.");
        client=label(L"",SS_ENDELLIPSIS);
        load=button(L"Load client file",Load);help=button(L"Setup help",Help);
        status=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL|WS_VSCROLL,0,0,0,0,window,nullptr,nullptr,nullptr);
        connect=button(L"Connect Google",Connect);cancel=button(L"Cancel sign-in",CancelConnect);
        enabled=CreateWindowExW(0,L"BUTTON",L"Automatically publish tasks with future reminders",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_AUTOCHECKBOX|BS_MULTILINE,0,0,0,0,window,reinterpret_cast<HMENU>(Enabled),nullptr,nullptr);
        sync=button(L"Sync now",Sync);disconnect=button(L"Disconnect",Disconnect);close=button(L"Close",Close);
        note=label(L"Changes sync while Perch is running and online. Already published reminders can alert after you exit. Local reminders also stay enabled. Disconnect leaves published events in Calendar.");
        palette.update();canvas=CreateSolidBrush(palette.canvas);fonts();update();viewport.attach(window,[this]{layout();});
    }
    void place(HWND control,int x,int y,int w,int h){viewport.place(control,x,y-58,w,h);}
    void layout() {
        RECT r{};GetClientRect(window,&r);int width=MulDiv(r.right,96,dpi),content=width-48;
        bool narrow=content<440;
        int noteHeight=ui::wrappedTextHeight(note,dpi,content,narrow?92:60);
        int height=58+viewport.begin(window,dpi,(narrow?580:482)+noteHeight);
        place(intro,24,70,content,narrow?76:52);
        int top=narrow?156:132;
        place(client,24,top,content,23);
        place(load,24,top+33,156,36);place(help,192,top+33,content-168,36);
        int statusTop=top+87,footer=height-(174+noteHeight);
        place(status,24,statusTop,content,footer-statusTop-12);
        place(connect,24,footer,156,36);place(cancel,192,footer,content-168,36);
        place(enabled,24,footer+48,content,48);place(note,24,footer+108,content,noteHeight);
        int gap=12,buttonWidth=(content-2*gap)/3;
        place(sync,24,height-54,buttonWidth,36);place(disconnect,24+buttonWidth+gap,height-54,buttonWidth,36);
        place(close,24+2*(buttonWidth+gap),height-54,buttonWidth,36);
        RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
    }
    void update() {
        if(!window)return;
        auto c=service.repository().calendarConnection();auto config=service.repository().calendarConfig();
        std::wstring configText=config.clientId.empty()?L"1. Load your Google Desktop OAuth client JSON file.":L"Desktop client: "+config.clientId;
        SetWindowTextW(client,configText.c_str());auto summary=service.summary();
        if(windowText(status)!=summary)SetWindowTextW(status,summary.c_str());
        EnableWindow(load,!service.busy());EnableWindow(connect,!service.busy()&&!config.clientId.empty());
        EnableWindow(enabled,!service.busy()&&service.signedIn()&&!c.blocked);
        SendMessageW(enabled,BM_SETCHECK,c.enabled?BST_CHECKED:BST_UNCHECKED,0);
        EnableWindow(sync,!service.busy()&&service.signedIn()&&c.enabled&&!c.blocked);
        EnableWindow(disconnect,!c.subject.empty());EnableWindow(cancel,service.connecting());
        InvalidateRect(window,nullptr,FALSE);
    }
    void command(int id) {
        switch(id) {
        case Load: {
            wchar_t path[32768]{};OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=GetAncestor(window,GA_ROOT);dialog.lpstrFilter=L"Google OAuth client (*.json)\0*.json\0All files\0*.*\0";dialog.lpstrFile=path;dialog.nMaxFile=32768;dialog.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;dialog.lpstrTitle=L"Choose a Google Desktop OAuth client file";
            if(GetOpenFileNameW(&dialog)) {
                auto client=googleDesktopClient(readClientFile(path));
                service.repository().setCalendarClient(client.first,client.second);
            } break;}
        case Connect:service.connect();break;
        case Enabled:service.setEnabled(SendMessageW(enabled,BM_GETCHECK,0,0)==BST_CHECKED);break;
        case Sync:service.syncNow();break;
        case Disconnect:service.disconnect();break;
        case CancelConnect:service.cancelConnect();break;
        case Help:ShellExecuteW(window,L"open",L"https://developers.google.com/identity/protocols/oauth2/native-app",nullptr,nullptr,SW_SHOWNORMAL);break;
        case Close:ui::closeTool(window);break;
        }
        update();
    }
    LRESULT dispatch(UINT message,WPARAM w,LPARAM l) {
        switch(message) {
        case WM_CREATE:{dpi=ui::windowDpi(window);controls();layout();return 0;}
        case WM_SIZE:if(close&&w!=SIZE_MINIMIZED)layout();return 0;
        case WM_DPICHANGED:{dpi=HIWORD(w);fonts();auto r=reinterpret_cast<RECT*>(l);SetWindowPos(window,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);layout();return 0;}
        case WM_SETTINGCHANGE:palette.update();DeleteObject(canvas);canvas=CreateSolidBrush(palette.canvas);RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);return 0;
        case WM_COMMAND:if(HIWORD(w)==BN_CLICKED)command(LOWORD(w));return 0;
        case WM_DRAWITEM:{const auto& item=*reinterpret_cast<DRAWITEMSTRUCT*>(l);bool disabled=(item.itemState&ODS_DISABLED)!=0,pressed=(item.itemState&ODS_SELECTED)!=0;
            ui::fill(item.hDC,item.rcItem,palette.canvas);ui::rounded(item.hDC,item.rcItem,static_cast<float>(px(8)),disabled?palette.disabledSurface:pressed?palette.selected:palette.surface,palette.line);
            ui::label(item.hDC,windowText(item.hwndItem),item.rcItem,normal,disabled?palette.muted:palette.text,DT_CENTER);
            if(item.itemState&ODS_FOCUS){RECT r=item.rcItem;InflateRect(&r,-px(4),-px(4));DrawFocusRect(item.hDC,&r);}return TRUE;}
        case WM_CTLCOLORSTATIC:case WM_CTLCOLOREDIT:{auto dc=reinterpret_cast<HDC>(w);SetTextColor(dc,palette.text);SetBkColor(dc,palette.canvas);return reinterpret_cast<LRESULT>(canvas);}
        case WM_ERASEBKGND:{RECT r{};GetClientRect(window,&r);FillRect(reinterpret_cast<HDC>(w),&r,canvas);return 1;}
        case WM_CLOSE:ui::closeTool(window);return 0;
        case WM_NCDESTROY:SetWindowLongPtrW(window,GWLP_USERDATA,0);window=nullptr;return 0;
        }
        return DefWindowProcW(window,message,w,l);
    }
    static LRESULT CALLBACK procedure(HWND hwnd,UINT message,WPARAM w,LPARAM l) {
        auto self=reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        if(message==WM_NCCREATE){self=static_cast<Impl*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);self->window=hwnd;SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));}
        if(!self)return DefWindowProcW(hwnd,message,w,l);
        try{return self->dispatch(message,w,l);}
        catch(const std::exception& e){ui::showMessage(hwnd,L"Google Calendar",L"Could not finish that action",fromUtf8(e.what()),true);self->update();return message==WM_CREATE?-1:0;}
    }
};
CalendarWindow::CalendarWindow(CalendarSyncService& s):impl_(new Impl(s)){}
CalendarWindow::~CalendarWindow()=default;
HWND CalendarWindow::show(HWND parent) {
    if(!IsWindow(impl_->window))ui::createTool(parent,L"Perch.Calendar",L"Google Calendar",Impl::procedure,impl_.get());
    impl_->update();return IsWindowEnabled(impl_->connect)?impl_->connect:impl_->load;
}
HWND CalendarWindow::handle() const {return impl_->window;}
void CalendarWindow::update(){impl_->update();}
bool CalendarWindow::translate(MSG& message) {
    if(!ui::belongsTo(impl_->window,message))return false;
    if(message.message==WM_KEYDOWN&&message.wParam==VK_ESCAPE){ui::closeTool(impl_->window);return true;}
    return false;
}
}
