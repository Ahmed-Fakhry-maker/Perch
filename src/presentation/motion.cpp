#include "motion.h"
#include <dwmapi.h>
#include <algorithm>
#include <atomic>
#include <cmath>

namespace dayapp { namespace ui {
bool motionEnabled() {
    BOOL on=TRUE;SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&on,0);return on!=FALSE;
}
double preciseNow() {
    static const double frequency=[]{LARGE_INTEGER f{};QueryPerformanceFrequency(&f);return f.QuadPart/1000.;}();
    LARGE_INTEGER value{};QueryPerformanceCounter(&value);return value.QuadPart/frequency;
}
static double animationClock=0,lastFrame=0;
double motionTime() {return animationClock;}
double easeOut(double t) {t=std::max(0.,std::min(1.,t));return 1-std::pow(1-t,4);}

struct Motion::Impl {
    struct Entry {const void* owner;std::function<bool()> step;unsigned serial;};
    static constexpr UINT frameMessage=WM_APP+1;
    std::vector<Entry> entries;
    unsigned serial=0;
    HWND window=nullptr;
    HANDLE quit=nullptr,active=nullptr,thread=nullptr;
    std::atomic<bool> pending{false};

    static DWORD WINAPI clock(void* data) {
        auto self=static_cast<Impl*>(data);HANDLE waits[]={self->quit,self->active};
        while(WaitForMultipleObjects(2,waits,FALSE,INFINITE)==WAIT_OBJECT_0+1) {
            double before=preciseNow();
            // Returns with the display's next refresh. Never spin if composition is unavailable.
            if(FAILED(DwmFlush())||preciseNow()-before<1)Sleep(8);
            // At most one frame is queued, so a slow frame drops the next instead of piling up.
            if(!self->pending.exchange(true)&&!PostMessageW(self->window,frameMessage,0,0))self->pending=false;
        }
        return 0;
    }
    static LRESULT CALLBACK procedure(HWND window,UINT message,WPARAM w,LPARAM l) {
        auto self=reinterpret_cast<Impl*>(GetWindowLongPtrW(window,GWLP_USERDATA));
        if(message==frameMessage&&self){self->pending=false;self->frame();return 0;}
        return DefWindowProcW(window,message,w,l);
    }
    void frame() {
        double now=preciseNow();animationClock+=std::min(50.,std::max(0.,now-lastFrame));lastFrame=now;
        std::vector<unsigned> due;
        for(auto& entry:entries)due.push_back(entry.serial);
        for(unsigned id:due) {
            // A step may start, replace or stop other steps.
            auto find=[&]{return std::find_if(entries.begin(),entries.end(),[&](const Entry& e){return e.serial==id;});};
            auto entry=find();if(entry==entries.end())continue;
            auto step=entry->step;bool more=false;
            try {more=step();}catch(...){}
            if(!more){entry=find();if(entry!=entries.end())entries.erase(entry);}
        }
        if(entries.empty())ResetEvent(active);
    }
};
Motion::Motion():impl_(new Impl) {
    WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.lpfnWndProc=Impl::procedure;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"Perch.Motion";
    RegisterClassExW(&wc);
    impl_->window=CreateWindowExW(0,wc.lpszClassName,L"",0,0,0,0,0,HWND_MESSAGE,nullptr,wc.hInstance,nullptr);
    impl_->quit=CreateEventW(nullptr,TRUE,FALSE,nullptr);impl_->active=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    if(impl_->window)SetWindowLongPtrW(impl_->window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(impl_));
    if(impl_->window&&impl_->quit&&impl_->active)impl_->thread=CreateThread(nullptr,64*1024,Impl::clock,impl_,STACK_SIZE_PARAM_IS_A_RESERVATION,nullptr);
}
Motion::~Motion() {
    if(impl_->quit)SetEvent(impl_->quit);
    // Windows ends the thread with the process if the display driver keeps it waiting.
    if(impl_->thread&&WaitForSingleObject(impl_->thread,500)!=WAIT_OBJECT_0)return;
    if(impl_->window)DestroyWindow(impl_->window);
    for(HANDLE handle:{impl_->thread,impl_->quit,impl_->active})if(handle)CloseHandle(handle);
    delete impl_;
}
Motion& Motion::shared(){static Motion motion;return motion;}
void Motion::run(const void* owner,std::function<bool()> step) {
    stop(owner);
    if(!impl_->thread){for(int i=0;i<1000&&step();++i){Sleep(8);animationClock+=8;}return;}
    if(impl_->entries.empty())lastFrame=preciseNow();
    impl_->entries.push_back({owner,std::move(step),++impl_->serial});
    SetEvent(impl_->active);
}
void Motion::stop(const void* owner) {
    auto& entries=impl_->entries;
    entries.erase(std::remove_if(entries.begin(),entries.end(),[&](const Impl::Entry& e){return e.owner==owner;}),entries.end());
}
bool Motion::idle() const {return impl_->entries.empty();}
bool Motion::running(const void* owner) const {
    for(auto& entry:impl_->entries)if(entry.owner==owner)return true;
    return false;
}

void HoverFade::set(HWND window,bool on) {
    auto item=std::find_if(items_.begin(),items_.end(),[&](const Item& i){return i.window==window;});
    if(item==items_.end()){if(!on)return;items_.push_back({window,0,on});}
    else item->on=on;
    if(!motionEnabled()) {
        if(on)items_.back().value=1;else items_.erase(std::find_if(items_.begin(),items_.end(),[&](const Item& i){return i.window==window;}));
        InvalidateRect(window,nullptr,FALSE);return;
    }
    if(!Motion::shared().running(this)){last_=motionTime();Motion::shared().run(this,[this]{return step();});}
}
bool HoverFade::step() {
    double now=motionTime(),change=std::min(1.,(now-last_)/110);last_=now;bool moving=false;
    for(auto& item:items_) {
        double next=item.on?std::min(1.,item.value+change):std::max(0.,item.value-change);
        if(next!=item.value){item.value=next;InvalidateRect(item.window,nullptr,FALSE);}
        if(next!=(item.on?1:0))moving=true;
    }
    items_.erase(std::remove_if(items_.begin(),items_.end(),[](const Item& i){return (!i.on&&i.value<=0)||!IsWindow(i.window);}),items_.end());
    return moving;
}
double HoverFade::value(HWND window) const {
    for(auto& item:items_)if(item.window==window)return item.value;
    return 0;
}
} }
