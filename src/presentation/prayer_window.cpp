#include "prayer_window.h"
#include "theme.h"
#include "responsive_layout.h"
#include "message_dialog.h"
#include "../platform/adhan_audio.h"
#include "../platform/google_time.h"
#include "../platform/prayer_location.h"
#include "../platform/task_time.h"
#include <commctrl.h>

#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif
#ifndef EM_SETCUEBANNER
#define EM_SETCUEBANNER 0x1501
#endif

namespace dayapp {
namespace {
enum { SearchCity=1001, Results, Method, School, Apply, Cancel, Forget, Change, Banner,
       Reminder=1050, Preview, FirstRow=1100 };
const int reminderMinutes[]={0,prayer::atPrayerTime,5,10,15,30};
constexpr int reminderCount=6;
const wchar_t* reminderNames[]={L"Off",L"At prayer time",L"5 minutes before",L"10 minutes before",L"15 minutes before",L"30 minutes before"};
const wchar_t* adhan=L"Adhan";
const wchar_t* names[]={L"Fajr",L"Dhuhr",L"Asr",L"Maghrib",L"Isha"};
const wchar_t* periods[]={L"Dawn",L"Noon",L"Afternoon",L"Sunset",L"Night"};
const wchar_t* methods[]={L"Automatic by city",L"Muslim World League",L"Egyptian General Authority of Survey",
                          L"North America (ISNA)",L"University of Islamic Sciences, Karachi",L"Umm al-Qura, Makkah"};
int localDay(const SYSTEMTIME& t){return civil::gregorianDay({t.wYear,t.wMonth,t.wDay});}
std::wstring hhmm(const SYSTEMTIME& t) {
    std::wostringstream s;
    s<<std::setfill(L'0')<<std::setw(2)<<t.wHour<<L':'<<std::setw(2)<<t.wMinute;
    return s.str();
}
std::wstring remaining(std::int64_t seconds) {
    if(seconds<60)return L"In under a minute";
    int minutes=static_cast<int>((seconds+59)/60);
    if(minutes<60)return L"In "+number(minutes)+L" min";
    return L"In "+number(minutes/60)+L"h"+(minutes%60?L" "+number(minutes%60)+L" min":L"");
}
void setText(HWND control,const std::wstring& text) {
    if(windowText(control)==text)return;
    SetWindowTextW(control,text.c_str());
    InvalidateRect(control,nullptr,FALSE);
}
}

struct PrayerWindow::Impl {
    GoogleClock& clock;
    std::wstring file,summary,problem;
    prayer::Preference choice;
    std::wstring recording;
    AdhanAudio audio;
    prayer::CityClock zone;
    prayer::Schedule times;
    int day=0,highlight=-1,dpi=96;
    bool editing=false;
    std::vector<prayer::City> matches;
    std::wstring nextTitle,nextValue,countdown,labels[prayer::Count];
    HWND window=nullptr,sidebar=nullptr,heading=nullptr,intro=nullptr,searchLabel=nullptr,search=nullptr;
    HWND results=nullptr,empty=nullptr,methodLabel=nullptr,method=nullptr,schoolLabel=nullptr,school=nullptr;
    HWND apply=nullptr,cancel=nullptr,forget=nullptr,status=nullptr;
    HWND change=nullptr,city=nullptr,date=nullptr,banner=nullptr,rows[prayer::Count]{},note=nullptr;
    HWND reminderLabel=nullptr,reminder=nullptr,preview=nullptr;
    HFONT normal=nullptr,title=nullptr,bold=nullptr,smallFont=nullptr;
    HBRUSH canvas=nullptr,surface=nullptr;
    ui::Palette palette;

    Impl(GoogleClock& source,const std::wstring& directory):clock(source),file(directory+L"\\prayer.ini"),recording(directory+L"\\adhan.mp3"){}
    ~Impl() {
        if(IsWindow(window))DestroyWindow(window);
        destroyFonts();
        if(canvas)DeleteObject(canvas);
        if(surface)DeleteObject(surface);
    }
    void setSummary(const std::wstring& value) {
        if(summary==value)return;
        summary=value;
        setText(sidebar,L"Prayer times, "+summary);
    }
    void restore() {
        try {
            choice=prayer::loadPreference(file);
            if(choice.city.id)zone.select(choice.city.zone);
        } catch(const std::exception& e) {problem=fromUtf8(e.what());}
        tick();
    }
    void tick() {
        if(!problem.empty()){setSummary(L"Check location");return;}
        if(!choice.city.id){setSummary(L"Set location");return;}
        try {
            auto now=clock.read().utcMilliseconds/1000;
            auto local=zone.local(now);
            int today=localDay(local),offset=utcOffsetMinutes(local,now);
            if(day!=today) {
                times=prayer::schedule(today,offset,choice.settings());
                day=today;
                for(int i=0;i<prayer::Count;++i) {
                    labels[i]=L"Unavailable";
                    if(!times.today.available)continue;
                    auto t=zone.local(times.today.utc[i]);
                    labels[i]=hhmm(t);
                    if(localDay(t)!=day)labels[i]+=localDay(t)>day?L" tomorrow":L" yesterday";
                }
            }
            auto next=times.today.available?times.next(now):prayer::Next{};
            highlight=-1;
            if(next.index>=0) {
                auto t=zone.local(next.utc);
                bool tomorrow=localDay(t)>day;
                if(times.today.utc[next.index]==next.utc)highlight=next.index;
                nextTitle=tomorrow?L"Next prayer   \u00b7   Tomorrow":L"Next prayer";
                nextValue=std::wstring(names[next.index])+L" at "+hhmm(t);
                countdown=remaining(next.utc-now);
                setSummary(L"Next "+std::wstring(names[next.index])+L" "+hhmm(t));
            } else {
                nextTitle=L"Next prayer";
                nextValue=L"Time unavailable";
                countdown.clear();
                setSummary(L"Time unavailable");
            }
            if(!window||editing||!IsWindowVisible(window))return;
            auto dateText=L"Today, "+civil::longDate(civil::gregorianDate(day))+L"   \u00b7   "+hhmm(local)+L" local time   \u00b7   "+utcOffsetText(offset);
            bool relayout=windowText(city)!=choice.city.name||windowText(date)!=dateText;
            setText(city,choice.city.name);
            setText(date,L"Today, "+civil::longDate(civil::gregorianDate(day))+L"   \u00b7   "+hhmm(local)+L" local time   \u00b7   "+utcOffsetText(offset));
            setText(banner,nextTitle+L", "+nextValue+L", "+countdown);
            for(int i=0;i<prayer::Count;++i)
                setText(rows[i],std::wstring(names[i])+L", "+periods[i]+L", "+labels[i]+(i==highlight?L", next prayer":L""));
            std::wstring footer=methods[choice.settings().method];
            footer+=choice.hanafi?L"   \u00b7   Hanafi Asr":L"   \u00b7   Standard Asr";
            if(next.index<0)footer+=L"\r\nNo complete schedule for this date. Check your local timetable.";
            else if(times.today.adjusted)footer+=L"\r\nHigh-latitude twilight times use the angle-based rule.";
            else footer+=L"\r\nTimes may differ from your local mosque's timetable.";
            relayout=relayout||windowText(note)!=footer;setText(note,footer);if(relayout)layout();
        } catch(const std::exception& e) {
            problem=fromUtf8(e.what());
            setSummary(L"Check location");
            if(window&&!editing)setup();
        }
    }
    void filter() {
        auto query=windowText(search);
        matches=prayer::findCities(query);
        SendMessageW(results,WM_SETREDRAW,FALSE,0);
        SendMessageW(results,LB_RESETCONTENT,0,0);
        for(const auto& match:matches)
            SendMessageW(results,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(match.name.c_str()));
        if(!matches.empty())SendMessageW(results,LB_SETCURSEL,0,0);
        SendMessageW(results,WM_SETREDRAW,TRUE,0);
        ShowWindow(results,matches.empty()?SW_HIDE:SW_SHOWNA);
        ShowWindow(empty,matches.empty()?SW_SHOWNA:SW_HIDE);
        setText(empty,query.find_first_not_of(L" \t")==std::wstring::npos?
            L"Type a city name to see matching locations.":L"No matches. Try another spelling or a nearby city.");
        EnableWindow(apply,!matches.empty());
        setText(status,L"");
        InvalidateRect(results,nullptr,TRUE);
    }
    void mode(bool setupMode) {
        editing=setupMode;
        setText(heading,editing?L"Where are you?":L"Prayer times");
        for(HWND c:{intro,searchLabel,search,results,methodLabel,method,schoolLabel,school,status,apply,cancel})
            ShowWindow(c,editing?SW_SHOWNA:SW_HIDE);
        ShowWindow(forget,editing&&choice.city.id?SW_SHOWNA:SW_HIDE);
        ShowWindow(empty,SW_HIDE);
        for(HWND c:{city,date,change,banner,note,reminderLabel,reminder,preview})ShowWindow(c,editing?SW_HIDE:SW_SHOWNA);
        for(HWND c:rows)ShowWindow(c,editing?SW_HIDE:SW_SHOWNA);
        layout();
    }
    void setup() {
        mode(true);
        SendMessageW(method,CB_SETCURSEL,choice.method,0);
        SendMessageW(school,CB_SETCURSEL,choice.hanafi,0);
        SetWindowTextW(search,choice.city.name.c_str());
        SendMessageW(search,EM_SETSEL,0,-1);
        setText(status,problem);
        SetFocus(search);
    }
    void display() {
        mode(false);
        for(int i=0;i<reminderCount;++i)if(reminderMinutes[i]==choice.reminderMinutes)SendMessageW(reminder,CB_SETCURSEL,i,0);
        tick();
        SetFocus(change);
    }
    bool due(PrayerAlert& alert) {
        if(!problem.empty()||!choice.city.id||!choice.reminderMinutes)return false;
        auto now=clock.read().utcMilliseconds/1000;
        auto event=choice.reminders.due(times,now,choice.reminderMinutes);
        if(event.index<0)return false;
        alert.index=event.index;alert.utc=event.utc;
        alert.title=event.utc>now?std::wstring(names[event.index])+L" at "+hhmm(zone.local(event.utc)):L"It's time for "+std::wstring(names[event.index]);
        alert.body=choice.city.name+(event.utc>now?L"\n"+remaining(event.utc-now):L"\n"+hhmm(zone.local(event.utc)));
        return true;
    }
    void acknowledge(const PrayerAlert& alert) {
        prayer::Next event;event.index=alert.index;event.utc=alert.utc;
        choice.reminders.acknowledge(event);
        prayer::savePrayerDelivery(file,alert.index,alert.utc);
    }
    void command(int id) {
        if(id==Preview) {
            bool playing=audio.play(recording);
            ui::showMessage(window,adhan,adhan,playing?L"Adhan preview. Press OK to stop.":L"The Adhan audio could not be played on this computer.",!playing);
            audio.stop();
            return;
        }
        if(id==Change){setup();return;}
        if(id==Cancel) {
            if(choice.city.id&&problem.empty())display();
            else ShowWindow(window,SW_HIDE);
        }
        if(id==Forget) {
            prayer::savePreference(file,{});
            auto delivered=choice.reminders;
            choice={};choice.reminders=delivered;problem.clear();day=0;
            tick();setup();
        }
        if(id!=Apply)return;
        auto index=static_cast<std::size_t>(SendMessageW(results,LB_GETCURSEL,0,0));
        if(index>=matches.size()){SetFocus(search);return;}
        prayer::Preference selected{matches[index],static_cast<prayer::Method>(SendMessageW(method,CB_GETCURSEL,0,0)),
                                    SendMessageW(school,CB_GETCURSEL,0,0)==1};
        selected.reminderMinutes=choice.reminderMinutes;
        selected.reminders=choice.reminders;
        prayer::CityClock selectedZone;
        selectedZone.select(selected.city.zone);
        prayer::savePreference(file,selected);
        choice=selected;zone=selectedZone;day=0;problem.clear();
        display();
    }

    ui::ResponsiveLayout viewport;
    int px(int value) const {return MulDiv(value,dpi,96);}
    HWND control(const wchar_t* type,const wchar_t* text,int id,DWORD style,DWORD ex=0) {
        auto child=CreateWindowExW(ex,type,text,WS_CHILD|style,0,0,0,0,window,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),nullptr,nullptr);
        if(!child)throw std::runtime_error("Could not create a prayer times control.");
        return child;
    }
    void destroyFonts(){for(HFONT f:{normal,title,bold,smallFont})if(f)DeleteObject(f);}
    void fonts() {
        destroyFonts();
        auto font=[&](int size,int weight){return CreateFontW(-px(size),0,0,0,weight,FALSE,FALSE,FALSE,
            DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");};
        normal=font(15,FW_NORMAL);title=font(26,FW_SEMIBOLD);bold=font(16,FW_SEMIBOLD);smallFont=font(13,FW_NORMAL);
        for(HWND c=GetWindow(window,GW_CHILD);c;c=GetWindow(c,GW_HWNDNEXT)) {
            HFONT f=c==heading?title:c==city?bold:c==note||c==date||c==status||c==intro?smallFont:normal;
            SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(f),TRUE);
        }
        SendMessageW(results,LB_SETITEMHEIGHT,0,px(26));
    }
    void theme() {
        palette=ui::Palette{};palette.update();
        if(canvas)DeleteObject(canvas);
        if(surface)DeleteObject(surface);
        canvas=CreateSolidBrush(palette.canvas);surface=CreateSolidBrush(palette.surface);
        RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
    }
    void controls() {
        auto label=[&](const wchar_t* value){return control(L"STATIC",value,0,SS_LEFT);};
        auto button=[&](const wchar_t* value,int id){return control(L"BUTTON",value,id,WS_TABSTOP|BS_OWNERDRAW);};
        heading=control(L"STATIC",L"Prayer times",0,WS_VISIBLE);
        intro=label(L"Choose a city for local prayer times. Your choice is saved offline.");
        searchLabel=label(L"&City or town");
        search=control(L"EDIT",L"",SearchCity,WS_TABSTOP|ES_AUTOHSCROLL,WS_EX_CLIENTEDGE);
        SendMessageW(search,EM_LIMITTEXT,128,0);
        SendMessageW(search,EM_SETCUEBANNER,TRUE,reinterpret_cast<LPARAM>(L"Search by city name"));
        results=control(L"LISTBOX",L"",Results,WS_TABSTOP|WS_VSCROLL|LBS_NOINTEGRALHEIGHT|LBS_NOTIFY,WS_EX_CLIENTEDGE);
        empty=control(L"STATIC",L"",0,SS_CENTER|SS_CENTERIMAGE);
        methodLabel=label(L"Calculation &method");
        method=control(L"COMBOBOX",L"",Method,WS_TABSTOP|CBS_DROPDOWNLIST);
        for(auto text:methods)SendMessageW(method,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(text));
        schoolLabel=label(L"&Asr time");
        school=control(L"COMBOBOX",L"",School,WS_TABSTOP|CBS_DROPDOWNLIST);
        for(auto text:{L"Standard",L"Hanafi"})SendMessageW(school,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(text));
        status=label(L"");
        forget=button(L"Forget location",Forget);
        cancel=button(L"Cancel",Cancel);
        apply=button(L"Show prayer times",Apply);
        change=button(L"Change location",Change);
        city=control(L"STATIC",L"",0,SS_ENDELLIPSIS|SS_NOPREFIX);
        date=label(L"");
        banner=control(L"STATIC",L"",Banner,SS_OWNERDRAW);
        for(int i=0;i<prayer::Count;++i)rows[i]=control(L"STATIC",L"",FirstRow+i,SS_OWNERDRAW);
        note=label(L"");
        reminderLabel=label(L"Adhan reminder (works with window closed)");
        reminder=control(L"COMBOBOX",L"",Reminder,WS_TABSTOP|CBS_DROPDOWNLIST);
        for(auto text:reminderNames)SendMessageW(reminder,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(text));
        preview=button(L"Preview Adhan",Preview);
        theme();fonts();viewport.attach(window,[this]{layout();});
    }
    void layout() {
        RECT client{};GetClientRect(window,&client);
        int w=MulDiv(client.right,96,dpi);
        int width=std::min(w-48,620),x=(w-width)/2;
        bool narrow=width<440;
        int cityHeight=ui::wrappedTextHeight(city,dpi,width,24),dateHeight=ui::wrappedTextHeight(date,dpi,width,23);
        int bannerTop=78+cityHeight+dateHeight,rowsTop=bannerTop+97;
        int noteHeight=ui::wrappedTextHeight(note,dpi,width,49);
        int h=viewport.begin(window,dpi,editing?(narrow?760:640):std::max(680,rowsTop+noteHeight+104+prayer::Count*52));
        auto place=[&](HWND c,int left,int y,int size,int height) {
            viewport.place(c,x+left,y,size,height);
        };
        place(heading,0,17,width-158,40);
        if(editing) {
            place(intro,0,62,width,38);
            place(searchLabel,0,103,width,22);place(search,0,131,width,31);
            int footer=narrow?h-330:h-196;
            place(results,0,168,width,footer-180);place(empty,0,168,width,footer-180);
            if(narrow) {
                place(methodLabel,0,footer,width,22);place(method,0,footer+28,width,220);
                place(schoolLabel,0,footer+66,width,22);place(school,0,footer+94,width,100);
                place(status,0,h-186,width,56);
                place(forget,0,h-120,width,40);place(cancel,0,h-64,90,40);place(apply,102,h-64,width-102,40);
            } else {
                place(methodLabel,0,h-174,width-145,22);place(method,0,h-146,width-145,220);
                place(schoolLabel,width-130,h-174,130,22);place(school,width-130,h-146,130,100);
                place(status,0,h-111,width,40);
                place(forget,0,h-64,140,40);place(cancel,width-270,h-64,90,40);place(apply,width-168,h-64,168,40);
            }
        } else {
            place(change,width-150,17,150,37);
            place(city,0,63,width,cityHeight);place(date,0,66+cityHeight,width,dateHeight);
            place(banner,0,bannerTop,width,84);
            int step=std::min(66,(h-rowsTop-noteHeight-104)/prayer::Count);
            for(int i=0;i<prayer::Count;++i)place(rows[i],0,rowsTop+i*step,width,step-4);
            place(note,0,rowsTop+10+prayer::Count*step,width,noteHeight);
            place(reminderLabel,0,h-86,width,22);
            place(reminder,0,h-60,width-162,150);place(preview,width-150,h-62,150,36);
        }
        // Owner-drawn statics retain their old pixels on a shrink unless invalidated.
        RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
    }
    void draw(const DRAWITEMSTRUCT& item) {
        auto dc=item.hDC;
        auto r=item.rcItem;
        int id=static_cast<int>(item.CtlID);
        ui::fill(dc,r,palette.canvas);
        if(id==Banner) {
            ui::rounded(dc,r,px(11),palette.rail,palette.highContrast?palette.line:palette.rail);
            RECT top{px(20),px(9),r.right-px(20),px(34)},bottom{px(20),px(33),r.right-px(20),px(73)};
            ui::label(dc,nextTitle,top,normal,palette.highContrast?palette.railText:palette.mint);
            ui::label(dc,nextValue,bottom,title,palette.railText);
            ui::label(dc,countdown,bottom,normal,palette.railText,DT_RIGHT);
        } else if(id>=FirstRow&&id<FirstRow+prayer::Count) {
            int i=id-FirstRow;
            bool next=i==highlight;
            auto bg=next?palette.selected:palette.surface;
            auto text=next&&palette.highContrast?palette.accentText:palette.text;
            auto muted=next&&palette.highContrast?palette.accentText:palette.muted;
            ui::rounded(dc,r,px(9),bg,next?palette.accent:palette.line);
            r.left=px(20);r.right-=px(20);
            ui::label(dc,names[i],r,bold,text);
            r.left=px(122);
            ui::label(dc,periods[i],r,normal,muted);
            ui::label(dc,labels[i],r,bold,text,DT_RIGHT);
            if(next&&labels[i].size()==5&&r.right>px(400)){r.right-=px(105);ui::label(dc,L"Next",r,smallFont,palette.highContrast?text:palette.accent,DT_RIGHT);}
        } else {
            bool primary=id==Apply,disabled=item.itemState&ODS_DISABLED,pressed=item.itemState&ODS_SELECTED;
            auto bg=disabled?palette.disabledSurface:primary?(pressed?palette.accentPressed:palette.accent):
                    pressed?palette.selected:palette.surface;
            auto fg=disabled?palette.muted:primary||(pressed&&palette.highContrast)?palette.accentText:
                    id==Forget?palette.danger:palette.text;
            ui::rounded(dc,r,px(9),bg,primary?bg:palette.line);
            ui::label(dc,windowText(item.hwndItem),r,normal,fg,DT_CENTER);
            if(item.itemState&ODS_FOCUS){InflateRect(&r,-px(4),-px(4));DrawFocusRect(dc,&r);}
        }
    }
    LRESULT dispatch(UINT message,WPARAM w,LPARAM l) {
        switch(message) {
        case WM_CREATE:controls();return 0;
        case WM_SIZE:if(note&&!IsIconic(window))layout();return 0;
        case WM_GETMINMAXINFO:ui::minimumClientSize(window,l,dpi,400,280);return 0;
        case WM_DPICHANGED:{
            dpi=HIWORD(w);fonts();auto r=reinterpret_cast<RECT*>(l);
            SetWindowPos(window,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);
            layout();return 0;}
        case WM_THEMECHANGED:case WM_SETTINGCHANGE:theme();return 0;
        case WM_COMMAND:
            if(LOWORD(w)==Reminder&&HIWORD(w)==CBN_SELCHANGE) {
                int index=static_cast<int>(SendMessageW(reminder,CB_GETCURSEL,0,0));
                if(index>=0&&index<reminderCount) {
                    auto selected=choice;selected.reminderMinutes=reminderMinutes[index];
                    try {prayer::savePreference(file,selected);choice=selected;}
                    catch(...) {
                        for(int i=0;i<reminderCount;++i)if(reminderMinutes[i]==choice.reminderMinutes)SendMessageW(reminder,CB_SETCURSEL,i,0);
                        throw;
                    }
                }
            }
            else if(LOWORD(w)==SearchCity&&HIWORD(w)==EN_CHANGE)filter();
            else if(LOWORD(w)==Results&&HIWORD(w)==LBN_DBLCLK)command(Apply);
            else if(HIWORD(w)==BN_CLICKED)command(LOWORD(w));
            return 0;
        case WM_DRAWITEM:draw(*reinterpret_cast<DRAWITEMSTRUCT*>(l));return TRUE;
        case WM_CTLCOLORSTATIC:{
            auto c=reinterpret_cast<HWND>(l);auto dc=reinterpret_cast<HDC>(w);
            SetTextColor(dc,c==status?palette.danger:c==heading||c==city?palette.text:palette.muted);
            SetBkColor(dc,palette.canvas);return reinterpret_cast<LRESULT>(canvas);}
        case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX:{
            auto dc=reinterpret_cast<HDC>(w);SetTextColor(dc,palette.text);SetBkColor(dc,palette.surface);
            return reinterpret_cast<LRESULT>(surface);}
        case WM_ERASEBKGND:{
            RECT r{};GetClientRect(window,&r);FillRect(reinterpret_cast<HDC>(w),&r,canvas);return 1;}
        case WM_CLOSE:ShowWindow(window,SW_HIDE);return 0;
        case WM_NCDESTROY:SetWindowLongPtrW(window,GWLP_USERDATA,0);window=nullptr;return 0;
        }
        return DefWindowProcW(window,message,w,l);
    }
    static LRESULT CALLBACK procedure(HWND hwnd,UINT message,WPARAM w,LPARAM l) {
        auto self=reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        if(message==WM_NCCREATE) {
            self=static_cast<Impl*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            self->window=hwnd;SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
        }
        if(!self)return DefWindowProcW(hwnd,message,w,l);
        try{return self->dispatch(message,w,l);}
        catch(const std::exception& e) {
            if(message==WM_CREATE)return -1;
            setText(self->status,fromUtf8(e.what()));return 0;
        }
    }
};

PrayerWindow::PrayerWindow(GoogleClock& clock,const std::wstring& directory):impl_(new Impl(clock,directory)){}
PrayerWindow::~PrayerWindow()=default;
void PrayerWindow::attach(HWND button){impl_->sidebar=button;impl_->restore();}
void PrayerWindow::tick(){impl_->tick();}
bool PrayerWindow::due(PrayerAlert& alert){return impl_->due(alert);}
bool PrayerWindow::playAdhan(){return impl_->audio.play(impl_->recording);}
void PrayerWindow::stopAdhan(){impl_->audio.stop();}
void PrayerWindow::acknowledge(const PrayerAlert& alert){impl_->acknowledge(alert);}
const std::wstring& PrayerWindow::summary()const{return impl_->summary;}
bool PrayerWindow::remindersEnabled()const{return impl_->choice.city.id&&impl_->choice.reminderMinutes!=0;}
bool PrayerWindow::remindersConfigured()const{return impl_->choice.city.id&&impl_->problem.empty()&&!impl_->countdown.empty();}
void PrayerWindow::show(HWND owner) {
    if(!impl_->window) {
        auto instance=reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(owner,GWLP_HINSTANCE));
        WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.lpfnWndProc=Impl::procedure;wc.hInstance=instance;
        wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));
        wc.lpszClassName=L"Perch.PrayerTimes";
        if(!RegisterClassExW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)
            throw std::runtime_error("Could not register the prayer times window.");
        impl_->dpi=ui::windowDpi(owner);
        MONITORINFO monitor{};monitor.cbSize=sizeof(monitor);
        GetMonitorInfoW(MonitorFromWindow(owner,MONITOR_DEFAULTTONEAREST),&monitor);
        auto r=monitor.rcWork;
        int width=std::min(impl_->px(564),static_cast<int>(r.right-r.left));
        int height=std::min(impl_->px(700),static_cast<int>(r.bottom-r.top));
        if(!CreateWindowExW(WS_EX_CONTROLPARENT,wc.lpszClassName,L"Prayer times - Perch",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN|WS_VSCROLL,
            r.left+(r.right-r.left-width)/2,r.top+(r.bottom-r.top-height)/2,width,height,owner,nullptr,instance,impl_.get()))
            throw std::runtime_error("Could not open prayer times.");
    }
    bool visible=IsWindowVisible(impl_->window);
    ShowWindow(impl_->window,IsIconic(impl_->window)?SW_RESTORE:SW_SHOW);
    SetForegroundWindow(impl_->window);
    if(!visible) {
        if(impl_->choice.city.id&&impl_->problem.empty())impl_->display();
        else impl_->setup();
    }
}
bool PrayerWindow::translate(MSG& message) {
    auto window=impl_->window;
    if(!window||(message.hwnd!=window&&!IsChild(window,message.hwnd)))return false;
    if(message.message==WM_KEYDOWN) {
        HWND focus=GetFocus();
        if((focus==impl_->method||focus==impl_->school||focus==impl_->reminder)&&SendMessageW(focus,CB_GETDROPPEDSTATE,0,0))return false;
        if(message.wParam==VK_ESCAPE) {
            if(impl_->editing)impl_->command(Cancel);
            else ShowWindow(window,SW_HIDE);
            return true;
        }
        if(message.wParam==VK_DOWN&&focus==impl_->search&&!impl_->matches.empty()){SetFocus(impl_->results);return true;}
        if(message.wParam==VK_RETURN) {
            if(focus==impl_->search||focus==impl_->results)focus=impl_->apply;
            if(focus==impl_->apply||focus==impl_->cancel||focus==impl_->forget||focus==impl_->change||focus==impl_->preview) {
                if(IsWindowEnabled(focus))SendMessageW(focus,BM_CLICK,0,0);
                return true;
            }
        }
    }
    return IsDialogMessageW(window,&message)!=FALSE;
}
}
