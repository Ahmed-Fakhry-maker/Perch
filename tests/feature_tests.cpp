#include "../src/application/notch_features.h"
#include "../src/application/notch_presenter.h"
#include "../src/application/media_clock.h"
#include "../src/application/prayer_reminder.h"
#include "../src/application/task_service.h"
#include "../src/domain/quick_capture.h"
#include "../src/infrastructure/sqlite_repository.h"
#include "../src/platform/google_time.h"
#include "../src/platform/task_time.h"
#include <iostream>

using namespace dayapp;
namespace {
int checks=0;
void expect(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
template<class F> void rejects(F action,const char* message) {
    bool rejected=false;try{action();}catch(const std::exception&){rejected=true;}
    expect(rejected,message);
}
std::int64_t at(int y,int m,int d,int h,int min=0) {
    SYSTEMTIME t{};t.wYear=static_cast<WORD>(y);t.wMonth=static_cast<WORD>(m);t.wDay=static_cast<WORD>(d);t.wHour=static_cast<WORD>(h);t.wMinute=static_cast<WORD>(min);
    return taskTimeFromLocal(t);
}
constexpr std::uint64_t minute=60000;
void run(FocusTimer& timer,std::uint64_t& now,int minutes,FocusEvent last) {
    FocusEvent event=FocusEvent::None;
    for(int i=0;i<minutes*60;++i){now+=1000;auto next=timer.tick(now);if(next!=FocusEvent::None)event=next;}
    expect(event==last,"interval ends with the expected event");
}
void focus() {
    FocusTimer timer;std::uint64_t now=5000;
    expect(!timer.active()&&timer.tick(now)==FocusEvent::None,"idle timer does nothing");
    timer.start(7,L"Draw",FocusDurations{},now);
    expect(timer.phase()==FocusPhase::Focus&&timer.remaining(now)==25*minute&&timer.session()==1,"defaults to 25 minutes");
    expect(timer.restMinutes()==5,"short break first");
    now+=10000;timer.tick(now);timer.pause(now);auto left=timer.remaining(now);
    now+=3600000;expect(timer.tick(now)==FocusEvent::None&&timer.remaining(now)==left,"pause freezes the time");
    timer.resume(now);expect(timer.remaining(now)==left,"resume continues from the same time");
    now+=FocusTimer::maximumGap+1;
    expect(timer.tick(now)==FocusEvent::Interrupted&&timer.paused()&&timer.remaining(now)==left,"a silent sleep pauses at the last tick");
    timer.resume(now);run(timer,now,25,FocusEvent::FocusFinished);
    expect(timer.phase()==FocusPhase::BreakPrompt&&timer.completedInCycle()==1,"focus ends with a choice");
    now+=minute;expect(timer.tick(now)==FocusEvent::None&&timer.phase()==FocusPhase::BreakPrompt,"never continues by itself");
    timer.startBreak(now);expect(timer.total()==5*minute,"short break length");
    run(timer,now,5,FocusEvent::BreakFinished);expect(timer.phase()==FocusPhase::NextPrompt,"break ends with a choice");
    timer.startNext(now);timer.skip();
    expect(timer.phase()==FocusPhase::NextPrompt&&timer.completedInCycle()==1,"skipped focus earns nothing");
    for(int i=2;i<=4;++i){timer.startNext(now);expect(timer.session()==i,"session number");run(timer,now,25,FocusEvent::FocusFinished);if(i<4)timer.skip();}
    expect(timer.longBreakNext()&&timer.restMinutes()==15,"fourth session earns the long break");
    timer.startBreak(now);expect(timer.total()==15*minute,"long break length");
    run(timer,now,15,FocusEvent::BreakFinished);timer.startNext(now);expect(timer.session()==1,"cycle restarts");
    timer.end();expect(!timer.active()&&!timer.task(),"end clears the session");
    FocusDurations odd;odd.focus=0;odd.rest=999;timer.start(0,L"",odd,now);
    expect(timer.durations().focus==1&&timer.durations().rest==120,"durations stay between 1 and 120");
}
void presenter() {
    NotchSnapshot s;
    expect(presentNotch(s).label==L"All done","empty count");
    s.open=5;expect(presentNotch(s).label==L"5 open","open count");
    s.showPrayer=true;expect(presentNotch(s).label==L"5 open","no prayer time falls back to the count");
    s.prayer=L"Next Asr 15:20";expect(presentNotch(s).activity==NotchActivity::Prayer,"opt-in prayer");
    s.power=true;s.powerSeconds=700;auto v=presentNotch(s);expect(v.label==L"Shutdown"&&v.value==L"in 12 min","scheduled power");
    s.stopwatch=true;s.stopwatchMs=728000;v=presentNotch(s);expect(v.activity==NotchActivity::Stopwatch&&v.value==L"12:08","stopwatch before power");
    s.stopwatchMs=4328000;expect(presentNotch(s).value==L"1:12:08","stopwatch hours");
    s.focus=FocusPhase::Focus;s.focusRemainingMs=1000000;s.focusProgress=.25;v=presentNotch(s);
    expect(v.activity==NotchActivity::Focus&&v.value==L"16:40"&&v.progress==.25,"focus before stopwatch");
    s.focusPaused=true;expect(presentNotch(s).label==L"Paused","paused label");
    s.focus=FocusPhase::BreakPrompt;expect(presentNotch(s).label==L"Take a break?","break choice");
    s.doneFeedback=true;expect(presentNotch(s).label==L"Done","completion before focus");
    s.duePreview=true;s.dueSeconds=299;expect(presentNotch(s).label==L"Due in 5 min","due before completion");
    s.powerSeconds=45;s.powerRestart=true;v=presentNotch(s);expect(v.label==L"Restart"&&v.value==L"00:45","final power minute first");
    NotchSnapshot m;m.open=2;m.media=m.mediaPlaying=m.mediaVideo=m.mediaTimed=true;m.mediaTitle=L"A talk";m.mediaElapsedMs=83999;m.mediaDurationMs=296000;
    v=presentNotch(m);expect(v.activity==NotchActivity::Video&&v.label==L"A talk"&&v.value==L"01:23 / 04:56","video with minutes and seconds");
    m.mediaVideo=false;m.mediaDurationMs=0;v=presentNotch(m);expect(v.activity==NotchActivity::Audio&&v.value==L"01:23","a live stream has no length");
    m.mediaTimed=false;expect(presentNotch(m).value.empty(),"no time when the app gives none");
    m.mediaPlaying=false;expect(presentNotch(m).activity==NotchActivity::MediaPaused,"paused media");
    m.power=true;m.powerSeconds=700;expect(isMedia(presentNotch(m).activity),"media before a distant shutdown");
    m.stopwatch=true;expect(presentNotch(m).activity==NotchActivity::Stopwatch,"stopwatch before media");
}
void mediaClock() {
    MediaClock clock;MediaSample s;
    clock.update(s,1000000,0);expect(!clock.visible(0),"nothing plays");
    s.present=s.playing=true;s.title=L"Song";s.positionMs=10000;s.durationMs=60000;s.updated=1000000;
    clock.update(s,1005000,500);expect(clock.visible(500)&&clock.timed()&&clock.elapsedMs(500)==15000,"the age of the report counts");
    clock.update(s,9999999,2500);expect(clock.elapsedMs(2500)==17000,"a changed Windows clock does not matter later");
    expect(clock.elapsedMs(900000)==60000,"never past the end");
    s.playing=false;clock.update(s,1010000,5500);expect(clock.elapsedMs(5500)==20000&&clock.elapsedMs(9500)==20000,"a pause holds the time");
    expect(clock.visible(35000)&&!clock.visible(35500),"paused media leaves after a moment");
    s.playing=true;clock.update(s,1050000,40000);expect(clock.visible(40000)&&clock.elapsedMs(41000)==21000,"and continues where it stopped");
    s.positionMs=30000;s.updated=1060000;s.rate=2;clock.update(s,1060000,50000);expect(clock.elapsedMs(51000)==32000,"seeking and double speed");
    MediaClock late;s.playing=false;late.update(s,1060000,1);expect(!late.visible(1),"media paused before Perch looked stays away");
    s.playing=true;s.updated=0;late.update(s,1060000,2);expect(late.visible(2)&&!late.timed(),"an app may give no time");
    SeeThrough see;
    expect(!see.update(true,false)&&!see.update(false,true),"the notch stays solid without both the pointer and the key");
    expect(see.update(true,true)&&see.update(true,false),"see-through lasts after the key, for a plain click");
    expect(!see.update(false,false)&&!see.update(true,false),"and ends when the pointer leaves");
    DuePreview due;
    expect(!due.update(1,1000,600,0),"not yet in the last five minutes");
    expect(due.update(1,1000,700,0)&&due.update(1,1000,702,2000),"three-second preview");
    expect(!due.update(1,1000,703,3000)&&!due.update(1,1000,710,10000),"shown once");
    expect(due.update(1,1100,801,11000),"a new time is announced again");
    expect(!due.update(2,900,901,12000),"never after the time passed");
}
void quickCapture() {
    const civil::Date today{2026,12,13};
    auto parse=[&](const wchar_t* text,bool noWhen=false,bool noStar=false){capture::Options o;o.ignoreWhen=noWhen;o.ignoreImportant=noStar;return capture::parse(text,today,o);};
    auto day=[](const capture::Suggestion& s,int y,int m,int d){return s.hasDate&&s.date.year==y&&s.date.month==m&&s.date.day==d;};
    auto time=[](const capture::Suggestion& s,int h,int m){return s.hasTime&&s.hour==h&&s.minute==m;};
    auto s=parse(L"Meeting tomorrow at 3pm #important");
    expect(s.title==L"Meeting"&&s.important&&day(s,2026,12,14)&&time(s,15,0)&&!s.conflict,"English example");
    s=parse(L"اجتماع غدًا الساعة ٣ مساءً #مهم");
    expect(s.title==L"اجتماع"&&s.important&&day(s,2026,12,14)&&time(s,15,0),"Arabic example");
    s=parse(L"Pick up coffee beans");expect(!s.any()&&s.title==L"Pick up coffee beans","plain text stays literal");
    s=parse(L"Meeting tomorrow at 3pm #important",true);expect(s.title==L"Meeting tomorrow at 3pm"&&s.important&&!s.hasDate,"removing the time restores its words");
    s=parse(L"Meeting tomorrow at 3pm #important",false,true);expect(s.title==L"Meeting #important"&&!s.important,"removing importance restores the tag");
    s=parse(L"Call Sam at 09:30 today");expect(s.title==L"Call Sam"&&day(s,2026,12,13)&&time(s,9,30),"24-hour time");
    s=parse(L"Rent on 2027-01-05 10:00");expect(s.title==L"Rent"&&day(s,2027,1,5)&&time(s,10,0),"ISO date");
    s=parse(L"Trip 15 Jan 8am");expect(s.title==L"Trip"&&day(s,2027,1,15)&&time(s,8,0),"past month means next year");
    s=parse(L"Dec 25, 2026 12am party");expect(s.title==L"party"&&day(s,2026,12,25)&&time(s,0,0),"month first and midnight");
    s=parse(L"noon check 12pm today");expect(time(s,12,0),"12pm is noon");
    s=parse(L"موعد 25/12/2026 الساعة ١٤:٣٠");expect(day(s,2026,12,25)&&time(s,14,30),"Arabic digits and 24-hour time");
    s=parse(L"Pay 5/6/2026 bill");expect(!s.hasDate&&s.title==L"Pay 5/6/2026 bill","ambiguous day and month stay literal");
    s=parse(L"Visit 31/2/2027 9:00");expect(s.invalid&&!s.hasDate,"impossible date is reported");
    s=parse(L"Call 25:00");expect(s.invalid,"impossible time is reported");
    s=parse(L"Call today tomorrow 9am");expect(s.conflict,"two days conflict");
    s=parse(L"Call today 9am 10am");expect(s.conflict,"two times conflict");
    s=parse(L"Meet tomorrow");expect(s.hasDate&&!s.hasTime,"missing time is visible to the caller");
    s=parse(L"Buy 3 apples in May");expect(!s.any(),"numbers and month names in prose stay literal");
    s=parse(L"Score 3:2 rematch");expect(!s.any(),"scores are not times");
    s=parse(L"Todayish plans");expect(!s.any(),"only whole words match");
    s=parse(L"29 Feb 9am leap");expect(day(s,2028,2,29),"next real 29 February");
    expect(parse(L"").title.empty()&&parse(L"   ").title.empty(),"empty input");
}
void repeats() {
    auto friday=at(2026,12,11,9);
    expect(nextRepeat(friday,RepeatDaily,friday)==at(2026,12,12,9),"daily");
    expect(nextRepeat(friday,RepeatWeekdays,friday)==at(2026,12,14,9),"weekday skips the weekend");
    expect(nextRepeat(friday,RepeatWeekly,friday)==at(2026,12,18,9),"weekly");
    expect(nextRepeat(at(2026,12,31,9),RepeatMonthly,at(2027,2,1,0))==at(2027,2,28,9),"short month uses its last day");
    expect(nextRepeat(at(2027,1,31,9),RepeatMonthly,at(2027,3,1,0))==at(2027,3,31,9),"later months return to the original day");
    expect(nextRepeat(friday,RepeatDaily,at(2030,6,1,10))==at(2030,6,2,9),"late completion moves past now");
    expect(nextRepeat(friday,RepeatDaily,at(2026,12,1,0))==at(2026,12,12,9),"early completion still moves forward");
    expect(localDayEnd(at(2026,12,13,15))==at(2026,12,14,0),"day ends at local midnight");
    auto now=at(2026,12,13,8);
    expect(friendlyTaskTime(at(2026,12,13,14,30),now)==L"Today, 14:30"&&friendlyTaskTime(at(2026,12,14,9),now)==L"Tomorrow, 09:00"&&
        friendlyTaskTime(at(2027,1,5,9),now)==L"Tue 5 Jan 2027, 09:00","readable dates");
}
void storage(const std::wstring& folder) {
    auto now=currentTime();
    SqliteRepository repository(L":memory:");TaskService service(repository);
    auto task=service.add(NewTask(L"Water plants",now+3600,15,true,RepeatDaily));
    expect(task.starred&&task.repeat==RepeatDaily&&task.reminderMinutes==15,"one insert keeps every choice");
    service.undo();expect(repository.counts().all==0,"one undo removes it");
    rejects([&]{service.add(NewTask(L"x",0,-1,false,RepeatDaily));},"repeat needs a date");
    task=service.add(NewTask(L"Water plants",now-100,0,false,RepeatDaily));
    expect(repository.dueReminders(now,8).size()==1,"due reminder");
    repository.markReminderDelivered(task,now);expect(repository.dueReminders(now,8).empty(),"delivered");
    auto next=service.toggleCompleted(task.id,now);
    auto moved=repository.get(task.id);
    expect(next>now&&moved.dueAt==next&&!moved.completed&&!moved.reminderDeliveredAt,"completing a repeat moves it on and rearms it");
    service.undo();moved=repository.get(task.id);
    expect(moved.dueAt==task.dueAt&&moved.reminderDeliveredAt==now&&repository.dueReminders(now,8).empty(),"undo does not replay the reminder");
    auto later=service.add(L"Snoozable",now-10,0);
    repository.markReminderDelivered(later,now);repository.snooze(later,now+600);
    expect(repository.dueReminders(now,8).empty()&&repository.nextReminderAt()==now+600,"snooze waits");
    expect(repository.dueReminders(now+600,8).size()==1,"snooze returns");
    service.edit(later.id,L"Snoozable",now+9000,0);expect(repository.get(later.id).snoozeUntil==0,"a new time clears the snooze");
    expect(repository.nextDue(now).id==later.id,"nearest due task");
    expect(repository.findDuplicate(L"SNOOZABLE",now+9000)==later.id&&!repository.findDuplicate(L"Snoozable",0),"duplicate needs the same title and time");
    auto end=now+5000;auto counts=repository.counts(end);
    expect(counts.today==1&&counts.upcoming==1,"today includes overdue");
    Query query;query.dayEnd=end;query.filter=Filter::Today;expect(repository.page(query,0,9).size()==1,"today list");
    query.filter=Filter::Upcoming;expect(repository.count(query)==1,"upcoming list");
    auto star=service.add(NewTask(L"Star",0,-1,true));
    expect(repository.position(star)==0&&repository.position(repository.get(task.id))==2,"position matches list order");
    repository.creditFocus(L"2026-12-13",25);repository.creditFocus(L"2026-12-13",50);
    auto day=repository.focusDay(L"2026-12-13");
    expect(day.sessions==2&&day.minutes==75&&repository.focusDay(L"2026-12-14").sessions==0,"focus totals by day");

    auto file=folder+L"\\old.db",copy=folder+L"\\copy.db";
    {
        SqliteRepository current(file);current.insert(NewTask(L"=SUM(1)",now+500,5,true));
        current.insert(NewTask(L"مهام \"quoted\"",0));
        current.backup(copy);
        rejects([&]{current.backup(file);},"backup cannot replace the open database");
        auto csv=current.exportCsv();
        expect(csv.find("\"'=SUM(1)\"")!=std::string::npos&&csv.find("\"\"quoted\"\"")!=std::string::npos,"CSV is escaped and formula-safe");
    }
    SqliteRepository target(folder+L"\\target.db");
    expect(target.importTasks(copy)==2&&target.importTasks(copy)==0,"import adds once");
    rejects([&]{target.importTasks(folder+L"\\missing.db");},"missing file is refused");
    expect(target.counts().important==1,"import keeps importance");
}
void alerts() {
    prayer::Schedule schedule;schedule.today.available=true;
    for(int i=0;i<prayer::Count;++i)schedule.today.utc[i]=1000000+i*10000;
    prayer::ReminderState state;auto time=schedule.today.utc[0];
    expect(state.due(schedule,time-1,prayer::atPrayerTime).index<0,"not before prayer time");
    expect(state.due(schedule,time,prayer::atPrayerTime).index==0&&state.due(schedule,time+90,prayer::atPrayerTime).index==0,"at prayer time");
    expect(state.due(schedule,time+prayer::lateAllowance,prayer::atPrayerTime).index<0,"not long after");
    state.acknowledge(state.due(schedule,time,prayer::atPrayerTime));
    expect(state.due(schedule,time+5,prayer::atPrayerTime).index<0,"plays once");
    expect(!needsSecureConfirmation(1000000,1200000)&&needsSecureConfirmation(1000000,1400000)&&needsSecureConfirmation(1400000,1000000),"large clock changes need HTTPS");
    expect(timesAgree(1000,9000)&&!timesAgree(1000,20000),"agreement window");
}
void featureSearch() {
    auto make=[](int id,const wchar_t* name,const wchar_t* words){NotchFeature f;f.id=id;f.name=name;f.words=words;return f;};
    std::vector<NotchFeature> all={make(1,L"Power schedule",L"shutdown restart اغلاق"),make(2,L"Calendar",L"hijri month schedule"),make(3,L"Focus session",L"timer"),make(4,L"Export to a spreadsheet",L"csv")};
    expect(matchFeatures(all,L"",5).empty()&&matchFeatures(all,L"   ",5).empty(),"nothing typed finds nothing");
    expect(matchFeatures(all,L"SHUT",5).size()==1&&matchFeatures(all,L"SHUT",5)[0].id==1,"other words match without case");
    auto both=matchFeatures(all,L"sched",5);expect(both.size()==2&&both[0].id==1,"a name ranks above other words");
    expect(matchFeatures(all,L"csv export",5).size()==1&&matchFeatures(all,L"csv focus",5).empty(),"every typed word must match");
    expect(matchFeatures(all,L"اغلاق",5).size()==1,"Arabic");
    expect(matchFeatures(all,L"heet",5).empty()&&matchFeatures(all,L"s",2).size()==2,"word starts only, with a limit");
}
}
int main() {
    wchar_t temporary[MAX_PATH]{};GetTempPathW(MAX_PATH,temporary);
    auto folder=std::wstring(temporary)+L"Perch.FeatureTests."+number(GetCurrentProcessId());int result=0;
    try {
        ensureDirectory(folder);focus();presenter();mediaClock();quickCapture();featureSearch();repeats();storage(folder);alerts();
        std::cout<<"PASS: "<<checks<<" feature checks (focus, notch priority, capture, repeats, storage, alerts).\n";
    }catch(const std::exception& error){std::cerr<<"FAIL after "<<checks<<": "<<error.what()<<'\n';result=1;}
    for(auto name:{L"old.db",L"copy.db",L"target.db"})DeleteFileW((folder+L"\\"+name).c_str());
    RemoveDirectoryW(folder.c_str());return result;
}
