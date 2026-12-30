#include "../src/platform/prayer_location.h"
#include "../src/platform/task_time.h"
#include "../src/application/prayer_reminder.h"
#include <iostream>

using namespace dayapp;
using namespace dayapp::prayer;
using civil::gregorianDay;
void expect(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}
std::int64_t midnight(int day) {
    return static_cast<std::int64_t>(day-gregorianDay({1970,1,1}))*86400;
}
void calculations() {
    int day=gregorianDay({2026,12,12});
    Settings egypt{30.06263,31.24967,Egyptian,false};
    auto times=schedule(day,120,egypt);
    auto today=times.today;
    expect(today.available&&!today.adjusted,"Cairo schedule");
    // Egyptian convention, 12 Dec 2026. Allow a minute for different city centers and rounding.
    // https://onlinehijri.com/en/prayer-times/cairo/monthly
    int reference[]={309,710,877,1016,1099};
    for(int i=0;i<Count;++i) {
        int minutes=static_cast<int>((today.utc[i]-midnight(day))/60)+120;
        expect(std::abs(minutes-reference[i])<=1,"Cairo reference time");
        expect(times.next(today.utc[i]-1).index==i,"One second before a prayer");
        expect(times.next(today.utc[i]).index==(i+1)%Count,"At a prayer boundary");
    }
    expect(times.next(today.utc[Isha]).utc==times.tomorrow.utc[Fajr],"Tomorrow's actual Fajr");
    expect(times.next(midnight(day)-7200).utc==today.utc[Fajr],"Fajr at local midnight");
    egypt.hanafi=true;
    expect(calculate(day,120,egypt).utc[Asr]>today.utc[Asr],"Hanafi Asr");
    egypt.method=WorldLeague;
    expect(calculate(day,120,egypt).utc[Fajr]>today.utc[Fajr],"Different dawn angle");
    Settings makkah{21.427,39.826,UmmAlQura,false};
    for(int evening:{16,17}) {
        auto sa=calculate(gregorianDay({2026,2,evening}),180,makkah);
        expect(sa.available&&sa.utc[Isha]-sa.utc[Maghrib]==(evening==17?120:90)*60,"Ramadan starts at sunset");
    }
    int june=gregorianDay({2026,6,21});
    auto london=calculate(june,60,{51.51,-.13,WorldLeague,false});
    expect(london.available&&london.adjusted,"High latitude twilight rule");
    expect(!calculate(june,120,{69.65,18.96,WorldLeague,false}).available,"Polar day has no sunset");
    auto late=schedule(june,180,{60.17,24.94,WorldLeague,false});
    auto now=midnight(june)-3*3600;
    expect(late.previous.available&&late.previous.utc[Isha]>now&&late.next(now).utc==late.previous.utc[Isha],
           "Yesterday's Isha after midnight");
    auto apia=calculate(june,780,{-13.83,-171.75,WorldLeague,false});
    expect(apia.available&&std::abs(apia.utc[Dhuhr]-midnight(june)+3600)<3600,"West of the date line");
}
void reminders() {
    auto times=schedule(gregorianDay({2026,12,12}),120,{30.06263,31.24967,Egyptian,false});
    ReminderState state;
    for(int i=0;i<Count;++i) {
        auto time=times.today.utc[i];
        expect(state.due(times,time-301,5).index<0,"No early prayer reminder");
        auto event=state.due(times,time-300,5);
        expect(event.index==i&&event.utc==time,"Every prayer at the lead boundary");
        expect(state.due(times,time-1,5).index==i,"Late tick still before prayer");
        expect(state.due(times,time,5).index<0,"No reminder at or after prayer time");
        expect(state.due(times,time-300,0).index<0,"Disabled reminders");
        state.acknowledge(event);
        expect(state.due(times,time-300,5).index<0,"Acknowledged reminder does not repeat");
        expect(state.due(times,time-60,5).index<0,"Clock rollback cannot repeat reminder");
    }
    auto tomorrow=times.tomorrow.utc[Fajr];
    expect(state.due(times,tomorrow-300,5).utc==tomorrow,"Next day's reminders rearm");
    expect(ReminderState{}.due(times,tomorrow-600,10).utc==tomorrow,"Chosen lead time");
    auto late=schedule(gregorianDay({2026,6,21}),180,{60.17,24.94,WorldLeague,false});
    auto isha=late.previous.utc[Isha];
    expect(ReminderState{}.due(late,isha-300,5).utc==isha,"Previous day's Isha crossing midnight");
    expect(ReminderState{}.due({},tomorrow-300,5).index<0,"Unavailable schedules never alert");
    int friday=gregorianDay({2026,12,18});
    auto week=schedule(friday,120,{30.06263,31.24967,Egyptian,false});
    auto nine=midnight(friday)+7*3600,maghrib=week.today.utc[Maghrib];
    expect(!kahfDue(week,friday,8,nine-1,0),"No Al-Kahf reminder before nine");
    expect(kahfDue(week,friday,9,nine,0)&&kahfDue(week,friday,16,maghrib-1,0),"Al-Kahf reminder from nine until Maghrib");
    expect(!kahfDue(week,friday,17,maghrib,0),"No Al-Kahf reminder after Maghrib");
    expect(!kahfDue(week,friday,9,nine,friday)&&kahfDue(week,friday,9,nine,friday-7),"Al-Kahf reminder once every Friday");
    for(int i=1;i<7;++i)expect(!kahfDue({},friday+i,9,nine+i*86400,0),"Al-Kahf reminder only on Friday");
    expect(kahfDue({},friday,9,nine,0),"Al-Kahf reminder without a prayer schedule");
}
void locations() {
    expect(findCities(L"   ").empty()&&findCities(L"Nowhere-12345").empty(),"Empty and missing cities");
    expect(findCities(L"a").size()==40,"Bounded city search");
    expect(findCities(L"Obour").at(0).country=="EG","Obour spelling");
    expect(findCities(L"Medina").at(0).country=="SA","Alternate city spelling");
    auto cairo=findCities(L"  cAiRo  ").at(0);
    expect(cairo.name==L"Cairo, Egypt"&&cairo.zone==L"Egypt Standard Time","Cairo search");
    expect(findCities(L"Grytviken").at(0).zone==L"UTC-02","The last time zone in the city list");
    expect(Preference{cairo}.settings().method==Egyptian,"Egyptian default");
    auto london=findCities(L"London");
    expect(london.size()>=2&&london[0].country=="GB"&&london[1].country=="CA","Disambiguate cities");
    CityClock zone;
    zone.select(london[0].zone);
    auto spring=midnight(gregorianDay({2026,3,29}));
    expect(zone.local(spring+3599).wHour==0&&zone.local(spring+3600).wHour==2,"London spring transition");
    zone.select(cairo.zone);
    expect(zone.local(midnight(gregorianDay({2026,12,12}))-1).wHour==1,"Cairo time independent of computer");
    zone.select(findCities(L"New York City").at(0).zone);
    expect(zone.local(spring).wDay==28,"New York local date");
    zone.select(findCities(L"Kathmandu").at(0).zone);
    expect(zone.local(spring).wHour==5&&zone.local(spring).wMinute==45,"Fractional offset");
    wchar_t path[MAX_PATH]{},file[MAX_PATH]{};
    expect(GetTempPathW(MAX_PATH,path)&&GetTempFileNameW(path,L"tdp",0,file),"Temporary settings file");
    expect(!loadPreference(file).city.id,"First run asks for a city");
    savePreference(file,{cairo,Karachi,true});
    auto saved=loadPreference(file);
    expect(saved.city.id==cairo.id&&saved.method==Karachi&&saved.hanafi,"Restored location and method");
    expect(saved.reminderMinutes==15,"Existing preferences default to fifteen minutes before");
    saved.reminderMinutes=10;
    savePreference(file,saved);
    auto event=schedule(gregorianDay({2026,12,12}),120,saved.settings()).today.utc[Fajr];
    savePrayerDelivery(file,Fajr,event);
    saved=loadPreference(file);
    expect(saved.reminderMinutes==10&&saved.reminders.delivered[Fajr]==event,"Reminder and delivery survive restart");
    expect(saved.reminders.due(schedule(gregorianDay({2026,12,12}),120,saved.settings()),event-300,15).index<0,
           "Restart cannot repeat delivered prayer");
    expect(saved.kahf&&!saved.kahfDay,"Al-Kahf reminder defaults on");
    saved.kahf=false;savePreference(file,saved);saveKahfDelivery(file,2461393);
    saved=loadPreference(file);
    expect(!saved.kahf&&saved.kahfDay==2461393,"Al-Kahf choice and delivery survive restart");
    saved.reminderMinutes=0;savePreference(file,saved);
    expect(loadPreference(file).reminderMinutes==0,"Disabled reminder persists");
    expect(loadPreference(file).lastReminder==10,"The timing survives while reminders are off");
    WritePrivateProfileStringW(L"Prayer",L"ReminderMinutes",L"-99",file);
    expect(loadPreference(file).reminderMinutes==15,"Invalid reminder lead falls back safely");
    savePreference(file,{});
    expect(!loadPreference(file).city.id,"Forget location");
    WritePrivateProfileStringW(L"Prayer",L"Location",L"360630 500 1",file);
    expect(!loadPreference(file).city.id,"Corrupt settings discarded");
    DeleteFileW(file);
}
int main() {
    try {
        calculations();reminders();locations();
        std::cout<<"PASS: Prayer calculations, reminders, next prayer, city search, time zones and saved settings.\n";
    } catch(const std::exception& e) {
        std::cerr<<"FAIL: "<<e.what()<<"\n";
        return 1;
    }
}
