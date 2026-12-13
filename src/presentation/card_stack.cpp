#include "card_stack.h"
#include "theme.h"
#include "motion.h"
#include "responsive_layout.h"
#include <commctrl.h>

namespace dayapp {
namespace {
const wchar_t* className=L"Perch.Card";
constexpr int firstAction=2100,cardWidth=372;
}
struct CardStack::Impl {
    struct View {
        Impl& stack;
        Card card;
        HWND window=nullptr,buttons[3]{};
        HFONT normal=nullptr,title=nullptr,fine=nullptr;
        ui::Palette palette;
        int dpi=96,height=0,titleHeight=0,bodyHeight=0;
        POINT from{},to{};double alpha=0,startAlpha=0;bool placed=false;
        ui::HoverFade fades;
        explicit View(Impl& owner,Card value):stack(owner),card(std::move(value)){palette.update();}
        ~View() {
            if(window){SetWindowLongPtrW(window,GWLP_USERDATA,0);DestroyWindow(window);}
            destroyFonts();
        }
        int px(int value) const {return MulDiv(value,dpi,96);}
        void destroyFonts(){for(HFONT f:{normal,title,fine})if(f)DeleteObject(f);normal=title=fine=nullptr;}
        HFONT font(int size,int weight) {
            return CreateFontW(-px(size),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
                CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        }
        int measure(const std::wstring& text,HFONT f,int limit) {
            HDC dc=GetDC(window);auto old=SelectObject(dc,f);
            RECT r{0,0,px(cardWidth-40),0};
            DrawTextW(dc,text.c_str(),-1,&r,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX);
            SelectObject(dc,old);ReleaseDC(window,dc);
            return std::min(MulDiv(r.bottom,96,dpi)+2,limit);
        }
        void layout() {
            destroyFonts();normal=font(14,FW_NORMAL);title=font(16,FW_SEMIBOLD);fine=font(12,FW_SEMIBOLD);
            titleHeight=measure(card.title,title,66);
            bodyHeight=card.body.empty()?0:measure(card.body,normal,80);
            int buttonY=44+titleHeight+(bodyHeight?bodyHeight+6:0)+14;
            height=buttonY+36+18;
            int count=static_cast<int>(card.actions.size()),width=(cardWidth-40-8*(count-1))/std::max(1,count);
            for(int i=0;i<count;++i)
                MoveWindow(buttons[i],px(20+i*(width+8)),px(buttonY),px(width),px(36),TRUE);
        }
        void paint(HDC dc) {
            RECT client{};GetClientRect(window,&client);ui::fill(dc,client,palette.surface);
            HBRUSH border=CreateSolidBrush(palette.line);FrameRect(dc,&client,border);DeleteObject(border);
            ui::fill(dc,{0,0,px(4),client.bottom},palette.accent);
            ui::label(dc,card.heading,{px(20),px(14),px(cardWidth-20),px(34)},fine,palette.accent);
            auto block=[&](const std::wstring& text,HFONT f,COLORREF color,int top,int size) {
                auto old=SelectObject(dc,f);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,color);
                RECT r{px(20),px(top),px(cardWidth-20),px(top+size)};
                DrawTextW(dc,text.c_str(),-1,&r,DT_WORDBREAK|DT_NOPREFIX|DT_END_ELLIPSIS|DT_EDITCONTROL|(ui::startsRightToLeft(text)?DT_RTLREADING|DT_RIGHT:0));
                SelectObject(dc,old);
            };
            block(card.title,title,palette.text,38,titleHeight);
            if(bodyHeight)block(card.body,normal,palette.muted,44+titleHeight,bodyHeight);
        }
        void drawButton(const DRAWITEMSTRUCT& item) {
            ui::Buffered buffer(item.hDC,item.rcItem);HDC dc=buffer.dc();
            bool primary=item.CtlID==firstAction,pressed=(item.itemState&ODS_SELECTED)!=0;double hot=fades.value(item.hwndItem);
            ui::fill(dc,item.rcItem,palette.surface);
            COLORREF back=primary?pressed?palette.accentPressed:ui::blend(palette.accent,palette.accentHover,hot):
                pressed?palette.selected:ui::blend(palette.surface,palette.hover,hot);
            ui::rounded(dc,item.rcItem,static_cast<float>(px(9)),back,primary?back:palette.line);
            bool inverted=palette.highContrast&&(pressed||hot>.5);
            ui::label(dc,windowText(item.hwndItem),item.rcItem,normal,primary||inverted?palette.accentText:palette.text,DT_CENTER);
            if(item.itemState&ODS_FOCUS){RECT r=item.rcItem;InflateRect(&r,-px(2),-px(2));ui::outlined(dc,r,static_cast<float>(px(7)),primary?palette.accentText:palette.accent,static_cast<float>(px(2)));}
        }
    };
    std::vector<std::unique_ptr<View>> views;
    double moveStart=0;
    ~Impl(){ui::Motion::shared().stop(this);}

    static LRESULT CALLBACK buttonProcedure(HWND hwnd,UINT message,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data) {
        auto view=reinterpret_cast<View*>(data);
        if(message==WM_MOUSEMOVE&&!GetPropW(hwnd,L"Perch.Hover")) {
            SetPropW(hwnd,L"Perch.Hover",reinterpret_cast<HANDLE>(1));view->fades.set(hwnd,true);
            TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};TrackMouseEvent(&track);
        }
        if(message==WM_MOUSELEAVE){RemovePropW(hwnd,L"Perch.Hover");view->fades.set(hwnd,false);}
        if(message==WM_ERASEBKGND)return 1;
        if(message==WM_NCDESTROY){RemovePropW(hwnd,L"Perch.Hover");RemoveWindowSubclass(hwnd,buttonProcedure,1);}
        return DefSubclassProc(hwnd,message,w,l);
    }
    static LRESULT CALLBACK procedure(HWND hwnd,UINT message,WPARAM w,LPARAM l) {
        auto view=reinterpret_cast<View*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        if(!view)return DefWindowProcW(hwnd,message,w,l);
        switch(message) {
        case WM_PAINT:{PAINTSTRUCT state{};HDC dc=BeginPaint(hwnd,&state);{RECT r{};GetClientRect(hwnd,&r);ui::Buffered buffer(dc,r);view->paint(buffer.dc());}EndPaint(hwnd,&state);return 0;}
        case WM_ERASEBKGND:return 1;
        case WM_DRAWITEM:view->drawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(l));return TRUE;
        case WM_COMMAND:
            if(HIWORD(w)==BN_CLICKED&&LOWORD(w)>=firstAction&&LOWORD(w)<firstAction+3)view->stack.choose(view,LOWORD(w)-firstAction);
            return 0;
        case WM_CLOSE:view->stack.choose(view,-1);return 0;
        case WM_DPICHANGED:{auto& stack=view->stack;view->dpi=HIWORD(w);view->layout();stack.arrange();InvalidateRect(hwnd,nullptr,TRUE);return 0;}
        case WM_SETTINGCHANGE:{auto& stack=view->stack;view->palette=ui::Palette{};view->palette.update();stack.arrange();RedrawWindow(hwnd,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);return 0;}
        case WM_DISPLAYCHANGE:view->stack.arrange();return 0;
        }
        return DefWindowProcW(hwnd,message,w,l);
    }
    void choose(View* view,int action) {
        std::function<void(int)> chosen=view->card.chosen;
        for(auto i=views.begin();i!=views.end();++i)if(i->get()==view) {
            // Remove the card first: the callback may show or close other cards.
            ShowWindow(view->window,SW_HIDE);
            std::unique_ptr<View> finished=std::move(*i);views.erase(i);arrange();
            if(chosen)chosen(action);
            return;
        }
    }
    // New cards slide in from the right. The others glide into the space that is left.
    void arrange() {
        RECT work{};SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
        int bottom=work.bottom;bool moving=false,animate=ui::motionEnabled();
        for(auto& view:views) {
            int width=view->px(cardWidth),height=view->px(view->height),margin=view->px(14);
            bottom-=height+margin;
            view->to={work.right-width-margin,std::max(static_cast<int>(work.top),bottom)};
            if(view->placed){RECT now{};GetWindowRect(view->window,&now);view->from={now.left,now.top};}
            else view->from={view->to.x+(animate?view->px(36):0),view->to.y};
            view->startAlpha=animate?view->alpha:1;
            POINT at=animate?view->from:view->to;
            SetLayeredWindowAttributes(view->window,0,static_cast<BYTE>(view->startAlpha*255),LWA_ALPHA);
            SetWindowPos(view->window,HWND_TOPMOST,at.x,at.y,width,height,SWP_NOACTIVATE|SWP_SHOWWINDOW);
            if(view->from.x!=view->to.x||view->from.y!=view->to.y||view->alpha<1)moving=true;
            if(!animate)view->alpha=1;
            view->placed=true;
        }
        ui::Motion::shared().stop(this);
        if(!moving||!animate)return;
        moveStart=ui::motionTime();
        ui::Motion::shared().run(this,[this]{
            double t=(ui::motionTime()-moveStart)/260,k=ui::easeOut(t);
            for(auto& view:views) {
                view->alpha=std::min(1.,view->startAlpha+(1-view->startAlpha)*t*1.6);if(t>=1)view->alpha=1;
                SetLayeredWindowAttributes(view->window,0,static_cast<BYTE>(view->alpha*255),LWA_ALPHA);
                SetWindowPos(view->window,nullptr,static_cast<int>(std::lround(view->from.x+(view->to.x-view->from.x)*k)),
                    static_cast<int>(std::lround(view->from.y+(view->to.y-view->from.y)*k)),0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
            }
            return t<1;
        });
    }
};
CardStack::CardStack():impl_(new Impl){}
CardStack::~CardStack()=default;
bool CardStack::show(Card card) {
    if(contains(card.key))return true;
    if(count()>=capacity)return false;
    auto instance=GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.lpfnWndProc=Impl::procedure;wc.hInstance=instance;wc.style=CS_DROPSHADOW;
    wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));wc.lpszClassName=className;
    if(!RegisterClassExW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
    std::unique_ptr<Impl::View> view(new Impl::View(*impl_,std::move(card)));
    RECT work{};SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    auto name=view->card.heading+L": "+view->card.title;
    view->window=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_CONTROLPARENT|WS_EX_LAYERED,className,name.c_str(),WS_POPUP|WS_CLIPCHILDREN,
        work.right-10,work.bottom-10,1,1,nullptr,nullptr,instance,nullptr);
    if(!view->window)return false;
    int corners=2;DwmSetWindowAttribute(view->window,33,&corners,sizeof(corners)); // rounded on Windows 11
    view->dpi=ui::windowDpi(view->window);
    for(std::size_t i=0;i<view->card.actions.size()&&i<3;++i)
        view->buttons[i]=CreateWindowExW(0,L"BUTTON",view->card.actions[i].c_str(),WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,0,0,0,0,view->window,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(firstAction+i)),instance,nullptr);
    for(HWND button:view->buttons)if(button)SetWindowSubclass(button,Impl::buttonProcedure,1,reinterpret_cast<DWORD_PTR>(view.get()));
    view->layout();
    SetWindowLongPtrW(view->window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(view.get()));
    HWND window=view->window;bool urgent=view->card.urgent;
    impl_->views.push_back(std::move(view));impl_->arrange();
    if(urgent)MessageBeep(MB_ICONINFORMATION);
    // Screen readers announce the alert without moving focus.
    NotifyWinEvent(EVENT_SYSTEM_ALERT,window,OBJID_ALERT,CHILDID_SELF);
    return IsWindowVisible(window)!=FALSE;
}
bool CardStack::contains(const std::wstring& key) const {
    for(auto& view:impl_->views)if(view->card.key==key)return true;
    return false;
}
int CardStack::count() const {return static_cast<int>(impl_->views.size());}
void CardStack::close(const std::wstring& key) {
    for(auto i=impl_->views.begin();i!=impl_->views.end();++i)if((*i)->card.key==key){impl_->views.erase(i);impl_->arrange();return;}
}
void CardStack::keepOnly(const std::wstring& prefix,const std::vector<std::wstring>& keys) {
    auto& views=impl_->views;
    auto stale=[&](const std::unique_ptr<Impl::View>& view) {
        return !view->card.key.compare(0,prefix.size(),prefix)&&std::find(keys.begin(),keys.end(),view->card.key)==keys.end();
    };
    auto end=std::remove_if(views.begin(),views.end(),stale);
    if(end!=views.end()){views.erase(end,views.end());impl_->arrange();}
}
void CardStack::expire(std::uint64_t now) {
    for(;;) {
        Impl::View* old=nullptr;
        for(auto& view:impl_->views)if(view->card.expiresAt&&now>=view->card.expiresAt)old=view.get();
        if(!old)return;
        impl_->choose(old,-1);
    }
}
bool CardStack::focusFirst() {
    if(impl_->views.empty())return false;
    SetForegroundWindow(impl_->views.front()->window);SetFocus(impl_->views.front()->buttons[0]);return true;
}
bool CardStack::translate(MSG& message) {
    for(auto& view:impl_->views)if(message.hwnd==view->window||IsChild(view->window,message.hwnd)) {
        if(message.message==WM_KEYDOWN&&message.wParam==VK_ESCAPE){impl_->choose(view.get(),-1);return true;}
        return IsDialogMessageW(view->window,&message)!=FALSE;
    }
    return false;
}
void CardStack::clear(){impl_->views.clear();}
}
