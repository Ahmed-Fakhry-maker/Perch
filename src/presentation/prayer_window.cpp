#include "prayer_window.h"
#include "board.h"
#include "message_dialog.h"
#include "../platform/adhan_audio.h"
#include "../platform/google_time.h"
#include "../platform/prayer_location.h"
#include "../platform/task_time.h"

namespace dayapp {
using ui::Canvas;using ui::Icon;using ui::Type;
using Look=ui::Parts::Look;
namespace {
enum { SearchCity=1001, Method=1003, School, Cancel=1006, Forget, Change,
       Reminder=1050, Preview, Kahf, Ramadan, RamadanStart, FirstResult=1100 };
constexpr int shownResults=3;
const int reminderMinutes[]={0,prayer::atPrayerTime,5,10,15,30};
constexpr int reminderCount=6;
const wchar_t* adhan=L"Adhan";
const wchar_t* names[]={L"Fajr",L"Dhuhr",L"Asr",L"Maghrib",L"Isha"};
const wchar_t* periods[]={L"Dawn",L"Noon",L"Afternoon",L"Sunset",L"Night"};
const wchar_t* methods[]={L"Automatic by city",L"Muslim World League",L"Egyptian General Authority of Survey",
                          L"North America (ISNA)",L"University of Islamic Sciences, Karachi",L"Umm al-Qura, Makkah",
                          L"Diyanet, Turkey",L"Kuwait",L"Qatar",L"Institute of Geophysics, Tehran"};
const wchar_t* shortMethods[]={L"By city",L"World League",L"Egyptian",L"North America",L"Karachi",L"Umm al-Qura",L"Diyanet",L"Kuwait",L"Qatar",L"Tehran"};
static_assert(sizeof(methods)/sizeof(*methods)==prayer::MethodCount&&sizeof(shortMethods)/sizeof(*shortMethods)==prayer::MethodCount,"Every method needs a name");
// Where Ramadan is begun by a local sighting, it can start later than in Makkah.
const int startAdjustments[]={0,-1,-2,1};
const wchar_t* startNames[]={L"As in Makkah",L"A day later",L"Two days later",L"A day earlier"};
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
    return L"In "+number(minutes/60)+L" h"+(minutes%60?L" "+number(minutes%60)+L" min":L"");
}
}

struct PrayerWindow::Impl:ui::Board {
    GoogleClock& clock;
    std::wstring file,summary,problem;
    prayer::Preference choice;
    std::wstring recording;
    AdhanAudio audio;
    prayer::CityClock zone;
    prayer::Schedule times;
    int day=0,highlight=-1;
    std::int64_t now=0;
    bool editing=false,shown=false;
    std::vector<prayer::City> matches;
    std::wstring countdown,labels[prayer::Count],shifts[prayer::Count],tomorrow,dateText,footer;
    HWND search=nullptr,cancel=nullptr,forget=nullptr,empty=nullptr,offline=nullptr,results[shownResults]{};
    HWND cards[prayer::Count]{},change=nullptr,reminder=nullptr;
    HWND method=nullptr,school=nullptr,preview=nullptr,kahf=nullptr,ramadan=nullptr,ramadanStart=nullptr,about=nullptr;

    Impl(GoogleClock& source,const std::wstring& directory):Board(L"Perch.PrayerTimes",L"Prayer times"),clock(source),file(directory+L"\\prayer.ini"),recording(directory+L"\\adhan.mp3"){}
    void setSummary(const std::wstring& value){summary=value;}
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
            now=clock.read().utcMilliseconds/1000;
            auto local=zone.local(now);
            int today=localDay(local),offset=utcOffsetMinutes(local,now);
            if(day!=today) {
                times=prayer::schedule(today,offset,choice.settings());
                day=today;
                for(int i=0;i<prayer::Count;++i) {
                    labels[i]=L"--:--";shifts[i]=L"Unavailable";
                    if(!times.today.available)continue;
                    auto t=zone.local(times.today.utc[i]);
                    labels[i]=hhmm(t);shifts[i]=localDay(t)==day?L"":localDay(t)>day?L"Tomorrow":L"Yesterday";
                }
            }
            auto next=times.today.available?times.next(now):prayer::Next{};
            auto fast=choice.ramadan?prayer::nextFastingMoment(times,day,now,choice.hijriAdjustment):prayer::FastingMoment{};
            highlight=next.index;tomorrow.clear();countdown.clear();
            if(next.index>=0) {
                auto t=zone.local(next.utc);
                countdown=remaining(next.utc-now);
                if(times.today.utc[next.index]!=next.utc)tomorrow=hhmm(t); // after Isha: tomorrow's Fajr
                setSummary(L"Next "+std::wstring(names[next.index])+L" "+hhmm(t));
            } else setSummary(L"Time unavailable");
            if(fast)setSummary((fast.iftar?L"Iftar ":L"Suhoor ends ")+hhmm(zone.local(fast.utc)));
            if(!window_||editing||!shown)return;
            dateText=L"Today, "+civil::longDate(civil::gregorianDate(day))+L"   \u00b7   "+hhmm(local)+L" local time   \u00b7   "+utcOffsetText(offset);
            footer=std::wstring(methods[choice.settings().method])+(choice.hanafi?L", Hanafi Asr. ":L", standard Asr. ");
            if(next.index<0)footer+=L"No complete schedule for this date. Check your local timetable.";
            else if(times.today.adjusted)footer+=L"High-latitude twilight times use the angle-based rule.";
            else footer+=L"Times may differ from your local mosque's timetable.";
            for(int i=0;i<prayer::Count;++i) {
                parts.title(cards[i],std::wstring(names[i])+L", "+shownTime(i)+L", "+state(i)+(i==highlight?L", next prayer":L""));
                parts.redraw(cards[i]);
            }
            parts.title(change,choice.city.name);parts.state(change,shortMethods[choice.settings().method]);
            parts.title(about,choice.city.name+L". "+dateText+L". "+footer);parts.redraw(about);
        } catch(const std::exception& e) {
            problem=fromUtf8(e.what());
            setSummary(L"Check location");
            if(window_&&!editing&&shown)setup();
        }
    }
    std::wstring shownTime(int i) const {return i==highlight&&!tomorrow.empty()?tomorrow:labels[i];}
    // The line under a time: how long until the next one, what has passed, and in Ramadan what the time means.
    std::wstring state(int i) const {
        if(i==highlight)return tomorrow.empty()?countdown:L"Tomorrow";
        if(!shifts[i].empty())return shifts[i];
        if(times.today.utc[i]<=now)return L"Passed";
        if(choice.ramadan&&prayer::fastingDay(day,choice.hijriAdjustment)&&(i==prayer::Fajr||i==prayer::Maghrib))return i==prayer::Fajr?L"Suhoor ends":L"Iftar";
        return periods[i];
    }

    void filter() {
        auto query=windowText(search);
        matches=prayer::findCities(query);
        bool typed=query.find_first_not_of(L" \t")!=std::wstring::npos;
        parts.title(empty,typed?L"No matches. Try another spelling or a nearby city.":L"Type a city name to see matching places.");
        scrollTo(0);relayout();
    }
    void setup() {
        editing=true;SetWindowTextW(search,choice.city.name.c_str());SendMessageW(search,EM_SETSEL,0,-1);
        filter();if(!problem.empty())say(problem,true);
        SetFocus(search);
    }
    void display() {
        editing=false;scrollTo(0);relayout();showSettings();tick();
        SetFocus(change);
    }
    void showSettings() {
        if(!window_)return;
        auto pick=[](HWND list,int item){if(item>=0&&selected(list)!=item)SendMessageW(list,CB_SETCURSEL,item,0);};
        for(int i=0;i<reminderCount;++i)if(reminderMinutes[i]==choice.reminderMinutes)pick(reminder,i);
        for(int i=0;i<4;++i)if(startAdjustments[i]==choice.hijriAdjustment)pick(ramadanStart,i);
        pick(method,choice.method);pick(school,choice.hanafi?1:0);
        parts.turn(kahf,choice.kahf);parts.turn(ramadan,choice.ramadan);
        if((IsWindowEnabled(ramadanStart)!=FALSE)!=choice.ramadan)EnableWindow(ramadanStart,choice.ramadan);
    }
    // Saves first: when that fails, the choice and what is shown stay as they were.
    void change_(prayer::Preference next) {
        try {prayer::savePreference(file,next);}catch(...) {showSettings();throw;}
        choice=next;day=0;showSettings();tick();
    }
    void setReminder(int minutes) {
        auto next=choice;next.reminderMinutes=minutes;
        if(minutes)next.lastReminder=minutes;else if(choice.reminderMinutes)next.lastReminder=choice.reminderMinutes;
        change_(next);
    }
    void setRamadan(bool on,int adjustment){auto next=choice;next.ramadan=on;next.hijriAdjustment=adjustment;change_(next);}
    void chooseCity(std::size_t index) {
        if(index>=matches.size()){SetFocus(search);return;}
        auto next=choice;next.city=matches[index];
        prayer::CityClock nextZone;nextZone.select(next.city.zone);
        prayer::savePreference(file,next);
        choice=next;zone=nextZone;day=0;problem.clear();say(L"");
        display();
    }
    bool due(PrayerAlert& alert) {
        if(!problem.empty()||!choice.city.id||!choice.reminderMinutes)return false;
        auto current=clock.read().utcMilliseconds/1000;
        auto event=choice.reminders.due(times,current,choice.reminderMinutes);
        if(event.index<0)return false;
        alert.index=event.index;alert.utc=event.utc;
        alert.title=event.utc>current?std::wstring(names[event.index])+L" at "+hhmm(zone.local(event.utc)):L"It's time for "+std::wstring(names[event.index]);
        alert.body=choice.city.name+(event.utc>current?L"\n"+remaining(event.utc-current):L"\n"+hhmm(zone.local(event.utc)));
        return true;
    }
    void acknowledge(const PrayerAlert& alert) {
        prayer::Next event;event.index=alert.index;event.utc=alert.utc;
        choice.reminders.acknowledge(event);
        prayer::savePrayerDelivery(file,alert.index,alert.utc);
    }
    int kahfDue() {
        if(!problem.empty()||!choice.city.id||!choice.kahf)return 0;
        auto current=clock.read().utcMilliseconds/1000;
        auto local=zone.local(current);
        return localDay(local)==day&&prayer::kahfDue(times,day,local.wHour,current,choice.kahfDay)?day:0;
    }
    void answerKahf(int friday) {
        choice.kahfDay=friday;
        prayer::saveKahfDelivery(file,friday);
    }
    void command(int id,int code) override {
        if(code==CBN_SELCHANGE) {
            auto next=choice;
            if(id==Reminder)setReminder(reminderMinutes[std::max(0,selected(reminder))]);
            else if(id==RamadanStart)setRamadan(choice.ramadan,startAdjustments[std::max(0,selected(ramadanStart))]);
            else if(id==Method){next.method=static_cast<prayer::Method>(std::max(0,selected(method)));change_(next);}
            else if(id==School){next.hanafi=selected(school)==1;change_(next);}
            return;
        }
        if(id==SearchCity&&code==EN_CHANGE){filter();return;}
        if(code!=BN_CLICKED)return;
        if(id>=FirstResult&&id<FirstResult+shownResults){chooseCity(static_cast<std::size_t>(from()+id-FirstResult));return;}
        switch(id) {
        case Ramadan:setRamadan(ui::Parts::on(ramadan),choice.hijriAdjustment);break;
        case Kahf:{auto next=choice;next.kahf=ui::Parts::on(kahf);change_(next);break;}
        case Preview:{
            bool playing=audio.play(recording);
            ui::showMessage(window_,adhan,adhan,playing?L"Adhan preview. Press OK to stop.":L"The Adhan audio could not be played on this computer.",!playing);
            audio.stop();break;}
        case Change:setup();break;
        case Cancel:if(choice.city.id&&problem.empty())display();else ui::closeTool(window_);break;
        case Forget:{
            prayer::savePreference(file,{});
            auto delivered=choice.reminders;auto kahfDay=choice.kahfDay;
            choice={};choice.reminders=delivered;choice.kahfDay=kahfDay;problem.clear();day=0;
            tick();setup();break;}
        }
    }
    bool key(const MSG& message) override {
        if(editing) {
            HWND focus=GetFocus();int at=-1,all=std::min(shownResults,static_cast<int>(matches.size())-from());
            for(int i=0;i<shownResults;++i)if(focus==results[i])at=i;
            if(message.wParam==VK_ESCAPE&&choice.city.id&&problem.empty()){display();return true;}
            if(message.wParam==VK_RETURN&&focus==search){run(FirstResult);return true;}
            if(message.wParam==VK_DOWN&&focus==search&&all>0){SetFocus(results[0]);return true;}
            if(message.wParam==VK_DOWN&&at>=0){if(at+1<all)SetFocus(results[at+1]);else scrollTo(from()+1);return true;}
            if(message.wParam==VK_UP&&at>=0){if(at)SetFocus(results[at-1]);else if(from())scrollTo(from()-1);else SetFocus(search);return true;}
        }
        return Board::key(message);
    }

    void make() override {
        for(int i=0;i<prayer::Count;++i)cards[i]=parts.picture(names[i],[this,i](Canvas& c) {
            bool next=i==highlight;double right=c.width-6;c.card(next);
            c.text(names[i],12,10,right,next?Type::SmallStrong:Type::Small,next?c.accent():c.muted());
            c.text(shownTime(i),12,32,right,Type::Large,c.text());
            c.text(state(i),12,66,right,Type::Small,next?c.accent():c.muted());
        });
        change=parts.card(Change,Icon::Prayer,L"City");parts.tip(change,L"Change the city");
        reminder=parts.choice(Reminder,Icon::Adhan,adhan,{L"Off",L"At prayer time",L"5 min before",L"10 min before",L"15 min before",L"30 min before"},0,true);
        method=parts.choice(Method,Icon::Table,L"Method",{L"Automatic by city",L"Muslim World League",L"Egyptian Survey",L"North America (ISNA)",L"Karachi University",
            L"Umm al-Qura, Makkah",L"Diyanet, Turkey",L"Kuwait",L"Qatar",L"Tehran"},0,true);
        school=parts.choice(School,Icon::Clock,L"Asr time",{L"Standard",L"Hanafi"},0,true);
        preview=parts.card(Preview,Icon::Play,L"Preview Adhan",L"Hear it now");
        kahf=parts.toggle(Kahf,Icon::Alarm,L"Al-Kahf on Fridays",false);parts.tip(kahf,L"Reminds you to read Surat Al-Kahf every Friday at 09:00");
        ramadan=parts.toggle(Ramadan,Icon::Ramadan,L"Suhoor and iftar",false);parts.tip(ramadan,L"During Ramadan the notch shows when suhoor ends and iftar begins");
        ramadanStart=parts.choice(RamadanStart,Icon::Calendar,L"Ramadan starts",{std::begin(startNames),std::end(startNames)},0,true);
        about=parts.picture(L"",[this](Canvas& c) {
            c.card();c.icon(Icon::Info,16,14,20,c.accent());
            c.text(choice.city.name,46,13,c.width-14,Type::Body,c.text());
            c.text(dateText,16,45,c.width-14,Type::Small,c.text());c.text(footer,16,64,c.width-14,Type::Small,c.muted());
        });
        search=parts.field(SearchCity,L"City or town",L"Search by city name",128);
        for(int i=0;i<shownResults;++i)results[i]=parts.row(FirstResult+i,Icon::Prayer,L"");
        cancel=parts.action(Cancel,L"Cancel",Look::Secondary);forget=parts.action(Forget,L"Forget location",Look::Danger);
        empty=parts.picture(L"",[this](Canvas& c) {
            c.card();c.icon(Icon::Search,16,14,20,c.accent());c.text(windowText(empty),46,13,c.width-14,Type::Body,c.text());
            c.text(L"The city list is part of Perch, so searching works offline.",16,45,c.width-14,Type::Small,c.muted());
        });
        offline=parts.picture(L"Your choice stays on this computer.",[](Canvas& c) {
            c.card();c.icon(Icon::Info,12,12,20,c.accent());c.text(L"Your choice stays on this computer.",42,13,c.width-8,Type::Small,c.muted());
        });
    }
    Rows rows() const override {return editing?Rows{std::max(shownResults,static_cast<int>(matches.size())),shownResults}:Rows{3,1};}
    void compose(int from) override {
        if(editing) {
            put(search,0,0,300,44);
            if(choice.city.id){put(cancel,0,52,146,44);put(forget,154,52,146,44);}else put(offline,0,52,300,44);
            if(matches.empty()){put(empty,308,0,412,96);return;}
            for(int i=0;i<shownResults&&from+i<static_cast<int>(matches.size());++i){parts.title(results[i],matches[from+i].name);put(results[i],308,33*i,412,30);}
            return;
        }
        if(from==0) {
            for(int i=0;i<prayer::Count;++i)put(cards[i],108.8*i,0,100.8,96);
            put(change,544,0,176,44);put(reminder,544,52,176,44);
        } else if(from==1) {
            HWND six[]={method,school,preview,ramadan,ramadanStart,kahf};
            for(int i=0;i<6;++i)put(six[i],242.67*(i%3),i/3*52,234.67,44);
        } else put(about,0,0,720,96);
    }
    LRESULT message(UINT message,WPARAM w,LPARAM l,bool& handled) override {
        if(message==WM_SHOWWINDOW){shown=w!=0;if(shown)tick();}
        return Board::message(message,w,l,handled);
    }
    HWND first() override {return editing?search:change;}
    void opened() override {
        if(shown)return;
        if(choice.city.id&&problem.empty())display();else setup();
    }
};

PrayerWindow::PrayerWindow(GoogleClock& clock,const std::wstring& directory):impl_(new Impl(clock,directory)){}
PrayerWindow::~PrayerWindow()=default;
void PrayerWindow::restore(){impl_->restore();}
void PrayerWindow::tick(){impl_->tick();}
bool PrayerWindow::due(PrayerAlert& alert){return impl_->due(alert);}
bool PrayerWindow::playAdhan(){return impl_->audio.play(impl_->recording);}
void PrayerWindow::stopAdhan(){impl_->audio.stop();}
bool PrayerWindow::adhanOn() const {return impl_->choice.city.id&&impl_->choice.reminderMinutes;}
bool PrayerWindow::turnAdhan(bool on) {
    if(!impl_->choice.city.id)return false;
    impl_->setReminder(on?impl_->choice.lastReminder:0);
    if(!on)stopAdhan();
    return true;
}
std::vector<std::wstring> PrayerWindow::reminderLeads(){return {L"At prayer time",L"5 min before",L"10 min before",L"15 min before",L"30 min before"};}
int PrayerWindow::reminderLead() const {
    for(int i=1;i<static_cast<int>(sizeof(reminderMinutes)/sizeof(reminderMinutes[0]));++i)if(reminderMinutes[i]==impl_->choice.lastReminder)return i-1;
    return 0;
}
void PrayerWindow::chooseReminderLead(int place){if(place>=0&&place<5&&adhanOn())impl_->setReminder(reminderMinutes[place+1]);}
bool PrayerWindow::kahfOn() const {return impl_->choice.city.id&&impl_->choice.kahf;}
bool PrayerWindow::turnKahf(bool on) {
    if(!impl_->choice.city.id)return false;
    auto next=impl_->choice;next.kahf=on;impl_->change_(next);return true;
}
int PrayerWindow::kahfDue(){return impl_->kahfDue();}
void PrayerWindow::answerKahf(int day){impl_->answerKahf(day);}
void PrayerWindow::acknowledge(const PrayerAlert& alert){impl_->acknowledge(alert);}
const std::wstring& PrayerWindow::summary()const{return impl_->summary;}
bool PrayerWindow::remindersEnabled()const{return impl_->choice.city.id&&(impl_->choice.reminderMinutes!=0||impl_->choice.kahf);}
bool PrayerWindow::remindersConfigured()const{return impl_->choice.city.id&&impl_->problem.empty()&&!impl_->countdown.empty();}
bool PrayerWindow::ramadanOn()const{return impl_->choice.ramadan;}
void PrayerWindow::turnRamadan(bool on){impl_->setRamadan(on,impl_->choice.hijriAdjustment);}
HWND PrayerWindow::show(HWND parent){return impl_->show(parent);}
HWND PrayerWindow::handle() const {return impl_->handle();}
bool PrayerWindow::translate(MSG& message){return impl_->translate(message);}
}
