#include "window.h"
#include "focus_window.h"
#include "stopwatch_window.h"
#include "local_calendar_window.h"
#include "prayer_window.h"
#include "power_window.h"
#include "shelf_window.h"
#include "settings_window.h"
#include "task_editor.h"
#include "theme.h"
#include "logo.h"
#include "tool_panel.h"
#include "message_dialog.h"
#include "motion.h"
#include "card_stack.h"
#include "notch_window.h"
#include "extras.h"
#include "../infrastructure/sqlite_repository.h"
#include "../platform/app_settings.h"
#include "../platform/tray.h"
#include "../platform/google_time.h"
#include "../platform/media_session.h"
#include <commdlg.h>
#include <shlobj.h>
#include <cstdio>
#include <ctime>

namespace dayapp {
namespace {
using namespace ui;
enum Feature { About = 104, OpenStopwatch = 303, OpenPower = 305, OpenLocalCalendar, OpenPrayer, ComposeTask, OpenShelf,
               ToggleNotch = 501, ToggleNotchPrayer, ToggleStartup, BackupCommand, ImportCommand, ExportCommand, OpenDataFolder, QuickCapture,
               OpenNotch, ExitWindow, FeatureFocus, FeatureAppearance, FeatureSettings, FeatureUndo, FeatureShortcut, ToggleAdhan = 517, ToggleNotchMedia, ToggleNotchFollow,
               AppearanceBase = 540, ListBase = 560, OpenNotchSettings = 580, OpenReminderSettings, OpenDataSettings, ReminderLead, ToggleKahf, ToggleNotchAside, ToggleNotchHover };
constexpr UINT hideNotchCommand = 6503; // posted, because hiding destroys the card that was clicked
int extra(ExtraSetting setting) { return static_cast<int>(setting); }
bool isOn(const NotchFeature& feature) { return feature.state == L"On" || feature.state == L"Shown in Ramadan"; }
const int captureHotkey = 1;
const Filter taskListFilters[] = {Filter::All, Filter::Today, Filter::Upcoming, Filter::Important, Filter::Completed};
constexpr int taskListCount = 5;
std::wstring addedDate(const Task& task) {
    std::time_t timestamp = static_cast<std::time_t>(task.createdAt);
    std::tm* local = std::localtime(&timestamp);
    if (!local) return L"Saved on this device";
    wchar_t text[64]{}; std::wcsftime(text, 64, L"Added %b %d, %Y", local);
    return text;
}
}

// The window that keeps Perch running. It is never shown: the notch is the whole interface,
// and this window receives the tray, hotkey, timer, power and session messages behind it.
struct MainWindow::Impl : NotchHost, ExtrasHost {
    SqliteRepository& repository;
    TaskService service;
    AppOptions options;
    GoogleClock googleClock;
    LocalCalendarWindow localCalendar;
    PrayerWindow prayers;
    TrayIcon tray;
    StartupEntry startup;
    AppSettings settings;
    CardStack cards;
    NotchWindow notch{*this};
    TaskEditor editor{[this](EditorAction action){editorAction(action);}};
    StopwatchWindow stopwatch;
    PowerWindow powerWindow;
    ShelfWindow shelf;
    FocusTimer focusTimer;
    FocusWindow focusWindow{focusTimer,{[this]{return settings.focus;},[this]{return focusDay();},
        [this](TaskId id,const std::wstring& title,const FocusDurations& durations){startFocus(id,title,durations);},[this]{focusChanged();}}};
    DuePreview duePreview;
    MediaSession media;
    MediaClock mediaClock;
    bool dueVisible=false,hotkeyRegistered=false,startHidden=false,running=false,logoMoving=false;
    bool pickingDate=false; // the calendar was opened from the editor and returns to it
    Task nearestDue;
    std::uint64_t doneUntil=0,kahfLater=0,shelvedUntil=0;
    int shelvedCount=0;
    FocusDay focusToday;
    std::wstring focusDate,pendingCreditDate;
    int pendingCreditMinutes=0;
    const UINT taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");
    std::wstring dataDirectory;
    HWND window = nullptr;
    Counts counts;
    std::int64_t dayEnd = 0;
    std::wstring status;
    bool failed = false;
    Extras extras;
    SettingsWindow general,notchSettings,reminderSettings,dataSettings;
    AboutWindow about;
    ExitQuestion exitQuestion{[this]{PostMessageW(window,WM_COMMAND,exitPerchCommand,0);}};
    int backedUp=0; // the day of a copy saved by hand since Perch started
    Impl(SqliteRepository& tasks, std::wstring directory, AppOptions appOptions)
        : repository(tasks), service(tasks), options(appOptions),
          googleClock(appOptions.synchronizeClock), localCalendar(googleClock), prayers(googleClock,directory), settings(directory),
          dataDirectory(std::move(directory)),
          extras(*this,dataDirectory,prayers,ExtrasOptions{appOptions.controlSystem,appOptions.network}),
          general(L"Perch.GeneralSettings",L"General",3,{
              {SettingItem::Option,AppearanceBase+2,Icon::Dark,L"Dark"},{SettingItem::Option,AppearanceBase+1,Icon::Light,L"Light"},
              {SettingItem::Option,AppearanceBase+3,Icon::Glass,L"Glass"},{SettingItem::Option,AppearanceBase,Icon::MatchWindows,L"Match Windows"},
              {SettingItem::Toggle,ToggleStartup,Icon::Startup,L"Start with Windows",appOptions.installed?L"":L"Not for portable copies"},
              {SettingItem::Choice,FeatureShortcut,Icon::Keyboard,L"Quick capture shortcut",L"Captures a task from any app",shortcutNames()},
              {SettingItem::Danger,ExitWindow,Icon::Exit,L"Exit Perch"}},[this]{return settingStates();},[this](int id,int choice){changeSetting(general,id,choice);}),
          notchSettings(L"Perch.NotchSettings",L"Notch",5,{
              {SettingItem::Toggle,ToggleNotch,Icon::Window,L"Stay on screen",L"When off, the Perch icon near the clock opens the notch"},
              {SettingItem::Toggle,ToggleNotchFollow,Icon::FollowScreen,L"Follow screen",L"Moves the notch to the screen you are using"},
              {SettingItem::Toggle,ToggleNotchAside,Icon::NotchAside,L"Hide behind windows",L"Steps aside while a window covers it. Rest the pointer at the top edge to bring it back"},
              {SettingItem::Toggle,ToggleNotchHover,Icon::NotchHover,L"Open on hover",L"Rest the pointer on the closed notch to open it. It closes when the pointer leaves"},
              {SettingItem::Toggle,ToggleNotchMedia,Icon::NotchMedia,L"Now playing",L"The music or video that plays, with its controls"},
              {SettingItem::Toggle,extra(ExtraSetting::LyricsInNotch),Icon::NotchLyrics,L"Lyrics",L"The line being sung"},
              {SettingItem::Toggle,ToggleNotchPrayer,Icon::NotchPrayer,L"Next prayer",L"The next prayer and the time left"},
              {SettingItem::Toggle,extra(ExtraSetting::Ramadan),Icon::Ramadan,L"Ramadan",L"Suhoor and iftar times during Ramadan"},
              {SettingItem::Toggle,extra(ExtraSetting::WeatherInNotch),Icon::NotchWeather,L"Weather",L"The temperature, when nothing else is going on"},
              {SettingItem::Toggle,extra(ExtraSetting::SystemInNotch),Icon::NotchSystem,L"System use",L"Processor and memory, when nothing else is going on"},
              {SettingItem::Toggle,extra(ExtraSetting::Bird),Icon::NotchBird,L"Perch bird",L"A small companion that reacts to what the notch shows"},
              {SettingItem::Toggle,extra(ExtraSetting::PrivacyDot),Icon::MuteMic,L"Mic dot",L"A dot while an app uses the microphone or camera"},
              {SettingItem::Card,extra(ExtraSetting::BirdOptions),Icon::Bird,L"Bird options"}},[this]{return settingStates();},[this](int id,int choice){changeSetting(notchSettings,id,choice);}),
          reminderSettings(L"Perch.ReminderSettings",L"Reminders",3,{
              {SettingItem::Toggle,ToggleAdhan,Icon::Adhan,L"Prayer time reminders",L"A card and the Adhan at each prayer"},
              {SettingItem::Choice,ReminderLead,Icon::Clock,L"When to remind",L"",PrayerWindow::reminderLeads()},
              {SettingItem::Toggle,ToggleKahf,Icon::Alarm,L"Al-Kahf on Fridays",L"Reminds you to read Surat Al-Kahf every Friday at 09:00"},
              {SettingItem::Toggle,extra(ExtraSetting::Water),Icon::Water,L"Drink water",L"The Water tool sets how often"},
              {SettingItem::Toggle,extra(ExtraSetting::Downloads),Icon::Download,L"Finished downloads",L"A card with ways to open the file, find it or keep it on the shelf"},
              {SettingItem::Toggle,extra(ExtraSetting::BatteryWarnings),Icon::Battery,L"Low battery",L"At 20% and at 10%"}},[this]{return settingStates();},[this](int id,int choice){changeSetting(reminderSettings,id,choice);}),
          dataSettings(L"Perch.DataSettings",L"Your data",2,{
              {SettingItem::Card,BackupCommand,Icon::Save,L"Back up tasks",L"Saves your tasks and settings where you choose. Perch also keeps a daily copy of your tasks."},
              {SettingItem::Card,OpenDataFolder,Icon::Folder,L"Open data folder"},{SettingItem::Card,ImportCommand,Icon::Import,L"Import tasks",L"From a Perch or Tandone file. Nothing here is replaced."},
              {SettingItem::Card,ExportCommand,Icon::Table,L"Export to a spreadsheet"}},[this]{return settingStates();},[this](int id,int choice){changeSetting(dataSettings,id,choice);}),
          about(dataDirectory) { appearance()=settings.appearance; themeMenusNow(); shelf.load(dataDirectory); }
    static void themeMenusNow() {Palette palette;palette.update();themeMenus(palette);}
    // Reads what the closed notch needs, then lets the open view follow.
    void refresh() {
        dayEnd=localDayEnd(currentTime());counts=repository.counts(dayEnd);
        armReminder();
        tasksChanged();
    }
    // Says what happened: in the notch while it is open, otherwise on a card.
    void notice(const std::wstring& message,bool error=false) {
        status=message;failed=error;
        if(running)return; // notchRun answers once, when the feature has finished
        answer();
    }
    void answer() {
        if(status.empty())return;
        auto text=status;status.clear();
        if(notch.open()){notch.say(text,failed);return;}
        Card card;card.key=L"answer";card.heading=failed?L"That didn't work":L"Perch";card.title=text;
        card.actions={L"OK"};card.expiresAt=GetTickCount64()+(failed?30000:8000);
        cards.close(L"answer");cards.show(std::move(card));
    }
    void report(const std::exception& error) {
        std::wstring text;
        try { text=fromUtf8(error.what()); } catch (...) { text=L"Something went wrong. Please try again."; }
        notice(text,true);
    }
    // Reminders ----------------------------------------------------------------------------
    void armReminder() {
        KillTimer(window,2);
        std::int64_t next=repository.nextReminderAt();
        if(!next) {cards.keepOnly(L"task:",{});return;}
        std::int64_t seconds=std::max<std::int64_t>(1,std::min<std::int64_t>(60,next-currentTime()));
        if(!SetTimer(window,2,static_cast<UINT>(seconds*1000),nullptr))
            throw std::runtime_error("Could not start reminders. Reopen Perch to try again.");
    }
    static std::wstring reminderKey(const Task& task) {
        return L"task:"+dayapp::number(task.id)+L":"+dayapp::number(task.dueAt)+L":"+dayapp::number(task.snoozeUntil);
    }
    // A reminder stays due until its card is answered, so exiting or a crash never loses it.
    void checkReminder() {
        KillTimer(window,2);
        try {
            auto pending=repository.dueReminders(currentTime(),32);
            std::vector<std::wstring> keys;
            for(const auto& task:pending)keys.push_back(reminderKey(task));
            cards.keepOnly(L"task:",keys);
            for(const auto& task:pending) {
                if(cards.count()>=CardStack::capacity)break;
                if(cards.contains(reminderKey(task)))continue;
                Card card;card.key=reminderKey(task);card.urgent=true;
                card.heading=task.dueAt<currentTime()-60?L"Task reminder, overdue":L"Task reminder";
                card.title=task.title;card.body=friendlyTaskTime(task.dueAt,currentTime());
                if(task.repeat)card.body+=std::wstring(L"  /  ")+repeatName(task.repeat);
                card.actions={L"Done",L"Snooze 10 min",L"Dismiss"};
                card.chosen=[this,task](int action){guard([&]{answerReminder(task,action);});};
                cards.show(std::move(card));
            }
            armReminder();
        } catch(...) { SetTimer(window,2,60000,nullptr); throw; }
    }
    void answerReminder(const Task& task,int action) {
        if(action==0) {service.toggleCompleted(task.id);endFocusIfGone();doneUntil=GetTickCount64()+900;}
        else if(action==1)repository.snooze(task,currentTime()+600);
        else repository.markReminderDelivered(task,currentTime());
        refresh();
    }
    template<class Action> void guard(Action action) {
        try {action();}catch(const std::exception& error){report(error);}
    }
    void checkPrayer() {
        PrayerAlert alert;
        if(!prayers.due(alert))return;
        auto key=L"prayer:"+dayapp::number(alert.utc);
        if(cards.contains(key))return;
        Card card;card.key=key;card.heading=L"Adhan";card.title=alert.title;card.body=alert.body;
        card.actions={L"Stop and dismiss"};card.expiresAt=GetTickCount64()+15*60000;
        card.chosen=[this,alert](int){guard([&]{prayers.stopAdhan();prayers.acknowledge(alert);});};
        if(!cards.show(std::move(card)))return;
        // Save delivery now: the Adhan must never play twice for one prayer.
        bool playing=prayers.playAdhan();
        prayers.acknowledge(alert);
        if(!playing)notice(L"The Adhan audio could not be played on this computer.",true);
    }
    // Stays until answered. Closing it any other way than Done asks again in an hour.
    void checkKahf() {
        int friday=prayers.kahfDue();
        if(!friday){cards.close(L"kahf");return;}
        if(cards.contains(L"kahf")||GetTickCount64()<kahfLater)return;
        Card card;card.key=L"kahf";card.heading=L"Friday reminder";card.title=L"Read Surat Al-Kahf";card.urgent=true;
        card.body=L"Before Maghrib today.";card.actions={L"Done",L"In 1 hour"};
        card.chosen=[this,friday](int action){guard([&]{
            if(action==0)prayers.answerKahf(friday);else kahfLater=GetTickCount64()+3600000;
        });};
        cards.show(std::move(card));
    }
    // Notch --------------------------------------------------------------------------------
    void tasksChanged() {
        nearestDue=repository.nextDue(currentTime());
        if(focusTimer.active()&&focusTimer.task()) {
            try {auto title=repository.get(focusTimer.task()).title;if(title!=focusTimer.title())focusTimer.rename(title);}catch(const std::exception&){}
        }
        notch.refresh();
    }
    void endFocusIfGone() {
        if(!focusTimer.active()||!focusTimer.task())return;
        bool gone=true;
        try {gone=repository.get(focusTimer.task()).completed;}catch(const std::exception&){}
        if(gone){focusTimer.end();cards.close(L"focus");}
    }
    void everySecond() {
        auto ticks=GetTickCount64();
        if(options.synchronizeClock)googleClock.sync();
        guard([&]{prayers.tick();checkPrayer();checkKahf();offerStartup();});
        cards.expire(ticks);
        guard([&]{
            auto now=currentTime();
            if(dayEnd&&now>=dayEnd)refresh();
            if(nearestDue.id&&nearestDue.dueAt<=now)nearestDue=repository.nextDue(now);
            dueVisible=duePreview.update(nearestDue.id,nearestDue.dueAt,now,ticks);
            advanceFocus(ticks);warnPower();
        });
        if(options.readMedia&&settings.notchMedia&&settings.notch)media.request();
        guard([&]{extras.tick();});
        notch.tick();if(focusWindow.visible())focusWindow.update();
    }
    // The notch is the only warning before a forced shutdown. While it is turned off, a card says it.
    void warnPower() {
        bool last=powerWindow.scheduled()&&powerWindow.due()-currentTime()<=60;
        if(!last){powerWarned=false;cards.close(L"power");return;}
        if(powerWarned||notch.enabled())return;
        Card card;card.key=L"power";card.heading=L"Power schedule";card.urgent=true;
        card.title=powerWindow.restart()?L"Restarting in less than a minute":L"Shutting down in less than a minute";
        card.body=L"Save your work now, or cancel it.";card.actions={L"Open Power schedule",L"OK"};
        card.chosen=[this](int action){if(action==0)guard([&]{openTool(OpenPower);});};
        powerWarned=cards.show(std::move(card));
    }
    bool powerWarned=false;
    std::wstring localDate() const {return civil::iso(civilDate(localTaskTime(currentTime())));}
    void advanceFocus(std::uint64_t ticks) {
        auto event=focusTimer.tick(ticks);
        if(event==FocusEvent::FocusFinished) {pendingCreditDate=localDate();pendingCreditMinutes=focusTimer.durations().focus;}
        if(event==FocusEvent::FocusFinished||event==FocusEvent::BreakFinished)announceFocus();
        // A failed write is retried here. The alert above is never repeated for it.
        if(pendingCreditMinutes) {
            repository.creditFocus(pendingCreditDate,pendingCreditMinutes);
            pendingCreditMinutes=0;focusDate.clear();
        }
    }
    void announceFocus() {
        bool rest=focusTimer.phase()==FocusPhase::BreakPrompt;
        MessageBeep(MB_ICONINFORMATION);
        if(notch.enabled())return; // The notch shows the choice without taking focus.
        Card card;card.key=L"focus";card.heading=L"Focus";
        card.title=rest?L"Nice work. Time for a break?":L"Ready for the next session?";
        card.body=focusTimer.title();
        card.actions=rest?std::vector<std::wstring>{L"Start break",L"Skip break"}:std::vector<std::wstring>{L"Start next session",L"End"};
        card.chosen=[this,rest](int action){guard([&]{
            auto now=GetTickCount64();
            if(rest){if(action==0)focusTimer.startBreak(now);else focusTimer.skip();}
            else if(action==0)focusTimer.startNext(now);else focusTimer.end();
            focusChanged();
        });};
        cards.close(L"focus");cards.show(std::move(card));
    }
    NotchSnapshot notchSnapshot() override {
        NotchSnapshot s;auto ticks=GetTickCount64();auto now=currentTime();
        s.open=counts.active;s.showPrayer=settings.notchPrayer&&prayers.remindersConfigured();s.prayer=prayers.summary();
        s.duePreview=dueVisible;s.dueSeconds=nearestDue.dueAt-now;s.doneFeedback=ticks<doneUntil;
        s.stopwatch=stopwatch.running()&&!notch.showing(stopwatch.handle());if(s.stopwatch)s.stopwatchMs=stopwatch.elapsed();
        s.focus=focusTimer.phase();s.focusPaused=focusTimer.paused();s.focusRemainingMs=focusTimer.remaining(ticks);s.focusProgress=focusTimer.progress(ticks);
        s.power=powerWindow.scheduled();if(s.power){s.powerRestart=powerWindow.restart();s.powerSeconds=powerWindow.due()-now;}
        if(options.readMedia&&settings.notchMedia) {
            mediaClock.update(media.latest(),utcMilliseconds(),ticks);
            s.media=mediaClock.visible(ticks);
            if(s.media) {
                s.mediaPlaying=mediaClock.playing();s.mediaVideo=mediaClock.video();s.mediaTitle=mediaClock.title();s.mediaArtist=mediaClock.artist();s.mediaAlbum=mediaClock.album();
                s.mediaTimed=mediaClock.timed();s.mediaElapsedMs=mediaClock.elapsedMs(ticks);s.mediaDurationMs=mediaClock.durationMs();
                s.mediaCanPrevious=mediaClock.canPrevious();s.mediaCanNext=mediaClock.canNext();
            }
        }
        if(ticks<shelvedUntil)s.shelved=shelvedCount;
        extras.snapshot(s);
        return s;
    }
    static std::int64_t utcMilliseconds() {
        FILETIME now{};GetSystemTimeAsFileTime(&now);
        return static_cast<std::int64_t>((static_cast<std::uint64_t>(now.dwHighDateTime)<<32|now.dwLowDateTime)/10000)-11644473600000LL;
    }
    Counts notchCounts() override {return repository.counts(dayEnd);}
    Query matches(const std::wstring& search) const {Query wanted;wanted.search=search;wanted.dayEnd=dayEnd;return wanted;}
    std::vector<Task> notchTasks(Filter filter,const std::wstring& search,int from,int limit) override {
        Query wanted=matches(search);wanted.filter=filter;
        auto tasks=repository.page(wanted,from,limit);
        if(filter==Filter::All&&search.empty())tasks.erase(std::remove_if(tasks.begin(),tasks.end(),[](const Task& t){return t.completed;}),tasks.end());
        return tasks;
    }
    int notchMatches(const std::wstring& search) override {return repository.count(matches(search));}
    // The notch shows this list as tiles and tabs, and searches it. Add new features here.
    std::vector<NotchFeature> notchFeatures() override {
        using Place=NotchCategory;
        // A tile puts the feature in its category's row; the others are found by searching.
        auto entry=[](int id,Icon icon,Place place,const wchar_t* name,const wchar_t* words,std::wstring state=L"") {
            NotchFeature f;f.id=id;f.icon=static_cast<int>(icon);f.category=place;f.name=name;f.words=words;f.state=std::move(state);return f;
        };
        auto onOff=[](bool on){return std::wstring(on?L"On":L"Off");};
        static const wchar_t* looks[]={L"Matches Windows",L"Light theme",L"Dark theme",L"Glass theme"};
        const std::wstring current=L"Current";
        auto now=GetTickCount64();
        bool focusing=focusTimer.active(),timing=stopwatch.running();
        std::wstring focusState=!focusing?dayapp::number(settings.focus.focus)+L" min":!focusTimer.timing()?L"Waiting for you":minutesSeconds((focusTimer.remaining(now)+999)/1000)+(focusTimer.paused()?L" paused":L" left");
        std::vector<NotchFeature> list={
            entry(ComposeTask,Icon::NewTask,Place::Tasks,L"New task",L"add create details date reminder repeat editor اضافة مهمة جديدة",L"Type or schedule").tile(1,L"New task"),
            entry(ListBase+1,Icon::Today,Place::Tasks,L"Today & overdue",L"today due tasks list اليوم",dayapp::number(counts.today)+L" due").tile(2,L"Today"),
            entry(ListBase+2,Icon::Upcoming,Place::Tasks,L"Upcoming tasks",L"later next scheduled list قادمة",dayapp::number(counts.upcoming)+L" planned").tile(3,L"Upcoming"),
            entry(ListBase+3,Icon::Star,Place::Tasks,L"Important tasks",L"starred favorite list مهمة",dayapp::number(counts.important)+L" starred").tile(4,L"Important"),
            entry(ListBase+4,Icon::Completed,Place::Tasks,L"Completed tasks",L"done finished reopen list مكتملة",dayapp::number(counts.completed)+L" done").tile(5,L"Completed"),
            entry(ListBase,Icon::List,Place::Tasks,L"All tasks",L"list everything open workspace window manage كل المهام",dayapp::number(counts.active)+L" open"),
            entry(QuickCapture,Icon::Capture,Place::Tasks,L"Quick capture",L"add a task fast type اضافة مهمة"),
            entry(FeatureUndo,Icon::Undo,Place::Tasks,L"Undo last change",L"revert restore تراجع",service.canUndo()?L"":L"Nothing to undo"),
            entry(FeatureFocus,Icon::Focus,Place::Day,L"Focus session",L"pomodoro timer break concentrate تركيز مؤقت",focusState).tile(1,L"Focus",true,focusing),
            entry(OpenStopwatch,Icon::Stopwatch,Place::Day,L"Stopwatch",L"timer laps time ساعة ايقاف",timing?minutesSeconds(stopwatch.elapsed()/1000):L"Stopped").tile(3,L"Stopwatch",true,timing),
            entry(OpenLocalCalendar,Icon::Calendar,Place::Day,L"Calendar",L"hijri gregorian month date clock تقويم هجري ميلادي تاريخ",shortDate()).tile(4,L"Calendar",true),
            entry(OpenPrayer,Icon::Prayer,Place::Prayer,L"Prayer times",L"adhan azan city salah kahf friday الكهف الجمعة صلاة الصلاة اذان مواقيت",nextPrayer()).tile(1,L"Prayer times",true,true),
            entry(OpenShelf,Icon::Shelf,Place::Files,L"File shelf",L"files drop drag keep tray documents later ملفات رف",shelf.count()?dayapp::number(shelf.count())+(shelf.count()==1?L" file":L" files"):L"Empty").tile(1,L"Shelf",true),
            entry(OpenPower,Icon::Power,Place::Pc,L"Power schedule",L"shut down shutdown restart computer off اغلاق ايقاف الجهاز",powerWindow.scheduled()?L"Scheduled":L"Not set").tile(7,L"Power",true,powerWindow.scheduled()),
            entry(FeatureAppearance,Icon::Theme,Place::Settings,L"Theme",L"appearance mode colors مظهر",looks[settings.appearance]),
            entry(FeatureSettings,Icon::Theme,Place::Settings,L"General settings",L"options preferences theme startup shortcut اعدادات",looks[settings.appearance]).tile(1,L"General",true),
            entry(OpenNotchSettings,Icon::NotchHide,Place::Settings,L"Notch settings",L"options preferences what the closed notch shows اعدادات").tile(2,L"Notch",true),
            entry(OpenReminderSettings,Icon::Alarm,Place::Settings,L"Reminder settings",L"options preferences notifications cards alerts اعدادات تذكير").tile(3,L"Reminders",true),
            entry(OpenDataSettings,Icon::Save,Place::Settings,L"Your data",L"backup import export folder copy settings بيانات",savedText()).tile(5,L"Your data",true),
            entry(BackupCommand,Icon::Save,Place::Settings,L"Back up tasks",L"backup save copy database نسخة احتياطية",L"Save a copy"),
            entry(About,Icon::Info,Place::Settings,L"About & shortcuts",L"help keyboard version مساعدة",L"Version 2.2").tile(6,L"About",true),
            entry(ImportCommand,Icon::Import,Place::Settings,L"Import tasks",L"restore backup tandone load استيراد"),
            entry(ExportCommand,Icon::Table,Place::Settings,L"Export to a spreadsheet",L"csv excel save tasks تصدير"),
            entry(OpenDataFolder,Icon::Folder,Place::Settings,L"Open data folder",L"files backups location مجلد"),
            entry(AppearanceBase+2,Icon::Dark,Place::Settings,L"Dark theme",L"night mode appearance داكن",settings.appearance==2?current:L""),
            entry(AppearanceBase+1,Icon::Light,Place::Settings,L"Light theme",L"day mode appearance فاتح",settings.appearance==1?current:L""),
            entry(AppearanceBase+3,Icon::Glass,Place::Settings,L"Glass theme",L"clear transparent blur frosted see-through acrylic mode appearance زجاج شفاف",settings.appearance==3?current:L""),
            entry(AppearanceBase,Icon::MatchWindows,Place::Settings,L"Match Windows theme",L"system automatic mode appearance",settings.appearance==0?current:L""),
            entry(FeatureShortcut,Icon::Keyboard,Place::Settings,L"Quick capture shortcut",L"hotkey global keyboard اختصار",captureShortcuts()[settings.shortcut].name),
            entry(ToggleAdhan,Icon::Adhan,Place::Settings,L"Prayer time reminders",L"adhan azan turn off on disable mute silence deactivate تذكير الصلاة اذان ايقاف",onOff(prayers.adhanOn())),
            entry(ToggleKahf,Icon::Alarm,Place::Settings,L"Surat Al-Kahf on Fridays",L"friday reminder kahf الكهف الجمعة",onOff(prayers.kahfOn())),
            entry(ToggleNotchPrayer,Icon::NotchPrayer,Place::Settings,L"Next prayer in the notch",L"show times صلاة",onOff(settings.notchPrayer)),
            entry(ToggleNotchMedia,Icon::NotchMedia,Place::Settings,L"What's playing in the notch",L"media video audio music song time now playing فيديو صوت موسيقى",onOff(settings.notchMedia)),
            entry(ToggleNotchFollow,Icon::FollowScreen,Place::Settings,L"Notch follows your screen",L"monitor display multiple screens move second شاشة",onOff(settings.notchFollow)),
            entry(ToggleNotchAside,Icon::NotchAside,Place::Settings,L"Notch steps aside for windows",L"hide behind maximized full screen cover tabs title bar auto hide تكبير اخفاء تلقائي",onOff(settings.notchAside)),
            entry(ToggleNotchHover,Icon::NotchHover,Place::Settings,L"Open the notch on hover",L"hover pointer mouse rest open automatically hot corner تمرير فتح",onOff(settings.notchHover)),
            entry(ToggleStartup,Icon::Startup,Place::Settings,L"Start with Windows",L"startup sign in boot login تشغيل",options.installed?onOff(startup.enabled(currentExecutable())):L"Not for portable copies"),
            entry(ToggleNotch,settings.notch?Icon::NotchHide:Icon::Window,Place::Settings,settings.notch?L"Hide the notch":L"Keep the notch visible",L"show notch turn off اخفاء"),
            entry(ExitWindow,Icon::Exit,Place::Settings,L"Exit Perch",L"quit close stop خروج")};
        extras.features(list);
        for(auto& f:list) { // how many of the settings on these screens are on
            if(f.id==OpenNotchSettings)f.state=dayapp::number((settings.notch?1:0)+countOn(list,{ToggleNotchFollow,ToggleNotchAside,ToggleNotchHover,ToggleNotchMedia,ToggleNotchPrayer,extra(ExtraSetting::LyricsInNotch),extra(ExtraSetting::Ramadan),
                extra(ExtraSetting::WeatherInNotch),extra(ExtraSetting::SystemInNotch),extra(ExtraSetting::Bird),extra(ExtraSetting::PrivacyDot)}))+L" on";
            else if(f.id==OpenReminderSettings)f.state=dayapp::number(countOn(list,{ToggleAdhan,ToggleKahf,extra(ExtraSetting::Water),extra(ExtraSetting::Downloads),extra(ExtraSetting::BatteryWarnings)}))+L" on";
        }
        return list;
    }
    static int countOn(const std::vector<NotchFeature>& list,const std::vector<int>& ids) {
        return static_cast<int>(std::count_if(list.begin(),list.end(),[&](const NotchFeature& f){return isOn(f)&&std::find(ids.begin(),ids.end(),f.id)!=ids.end();}));
    }
    // Settings screens ---------------------------------------------------------------------
    static std::vector<std::wstring> shortcutNames() {
        std::vector<std::wstring> names;for(int i=0;i<captureShortcutCount;++i)names.push_back(captureShortcuts()[i].name);return names;
    }
    // The copies Perch keeps by itself: how many, and the day of the last one.
    std::pair<int,int> dailyCopies() const {
        int count=0,last=0;WIN32_FIND_DATAW found{};HANDLE search=FindFirstFileW((dataDirectory+L"\\backups\\tasks-????-??-??.db").c_str(),&found);
        if(search==INVALID_HANDLE_VALUE)return {0,0};
        do {
            int y=0,m=0,d=0;if(swscanf_s(found.cFileName,L"tasks-%d-%d-%d.db",&y,&m,&d)!=3||m<1||m>12||d<1||d>31)continue;
            ++count;last=std::max(last,civil::gregorianDay({y,m,d}));
        } while(FindNextFileW(search,&found));
        FindClose(search);return {count,last};
    }
    std::wstring savedText() const {
        int last=std::max(backedUp,dailyCopies().second),today=civil::gregorianDay(civilDate(localTaskTime(currentTime())));
        if(!last)return L"Not saved yet";
        if(last>=today)return L"Saved today";
        if(last==today-1)return L"Saved yesterday";
        auto date=civil::gregorianDate(last);return L"Saved "+dayapp::number(date.day)+L" "+std::wstring(civil::monthName(date.month)).substr(0,3);
    }
    SettingsWindow::States settingStates() {
        SettingsWindow::States all;
        for(auto& f:notchFeatures()){auto& s=all[f.id];s.on=isOn(f);s.enabled=f.state!=L"No battery";}
        for(int i=0;i<4;++i)all[AppearanceBase+i].on=settings.appearance==i;
        all[ToggleNotch].on=settings.notch;all[ToggleStartup].enabled=options.installed;
        all[FeatureShortcut].choice=settings.shortcut;
        all[ReminderLead].choice=prayers.reminderLead();all[ReminderLead].enabled=prayers.adhanOn();
        all[ExitWindow].line=L"Asks first if a timer runs";all[extra(ExtraSetting::BirdOptions)].line=L"Its moods";
        int copies=dailyCopies().first;
        all[BackupCommand].line=savedText();all[OpenDataFolder].line=copies?dayapp::number(copies)+(copies==1?L" daily copy":L" daily copies"):L"Tasks and settings";
        all[ImportCommand].line=L"From a backup";all[ExportCommand].line=L"CSV";
        return all;
    }
    // The card itself shows that a setting changed, so only problems and results are said in words.
    void changeSetting(SettingsWindow& screen,int id,int choice) {
        if(id==ToggleNotch&&settings.notch){PostMessageW(window,WM_COMMAND,hideNotchCommand,0);return;}
        status.clear();running=true;bool wrong=false;
        try {
            if(id==FeatureShortcut)chooseShortcut(choice);
            else if(id==ReminderLead)prayers.chooseReminderLead(choice);
            else if(!extras.run(id,POINT{}))settingsCommand(id);
        } catch(const std::exception& error) {report(error);wrong=true;}
        running=false;
        bool tells=id==FeatureShortcut||id==BackupCommand||id==ImportCommand||id==ExportCommand;
        if(!wrong&&!tells&&notch.showing(screen.handle()))status.clear();
        answer();
    }
    std::wstring nextPrayer() const { // the tile says Asr 14:42; the closed notch says Next Asr 14:42
        auto text=prayers.summary();return text.compare(0,5,L"Next ")?text:text.substr(5);
    }
    static std::wstring shortDate() { // Wed 23 Dec
        SYSTEMTIME now{};GetLocalTime(&now);wchar_t text[40]{};
        GetDateFormatEx(L"en-GB",0,&now,L"ddd d MMM",text,40,nullptr);return text;
    }
    void notchRun(int id,POINT menuAt) override {
        status.clear();running=true;
        try {
            if(id>=ListBase&&id<ListBase+taskListCount)notch.showList(taskListFilters[id-ListBase],window);
            else switch(id) {
            case FeatureShortcut:openTool(FeatureSettings);general.focus(FeatureShortcut);break;
            case FeatureAppearance:openTool(FeatureSettings);break;
            case FeatureUndo:if(service.canUndo()){notchUndo();notice(L"Last change undone.");}break;
            case ToggleStartup:if(options.installed)settingsCommand(id);break;
            case ComposeTask:notchCompose(NewTask());break;
            case FeatureSettings:case OpenNotchSettings:case OpenReminderSettings:case OpenDataSettings:case About:
            case FeatureFocus:case OpenStopwatch:case OpenPower:case OpenLocalCalendar:case OpenPrayer:case OpenShelf:openTool(id);break;
            default:if(!extras.run(id,menuAt))settingsCommand(id);
            }
        } catch(const std::exception& error) {report(error);}
        running=false;
        if(IsWindow(window))answer();
    }
    void afterChange() {endFocusIfGone();refresh();}
    void notchDelete(TaskId id) override {service.remove(id);if(editor.handle()&&editing()==id)editor.clear();afterChange();}
    void notchComplete(TaskId id) override {
        auto next=service.toggleCompleted(id);
        if(!notch.open())doneUntil=GetTickCount64()+900;
        afterChange();
        if(next)notice(L"Done for now. Next: "+friendlyTaskTime(next,currentTime())+L".");
    }
    void notchStar(TaskId id) override {service.toggleStarred(id);refresh();}
    void notchAdd(const NewTask& task) override {
        service.add(task);
        // The task is saved. A failed refresh is reported without asking for another write.
        guard([&]{afterChange();});
    }
    TaskId notchDuplicate(const std::wstring& title,std::int64_t dueAt) override {return repository.findDuplicate(title,dueAt);}
    bool notchCanUndo() override {return service.canUndo();}
    void notchUndo() override {
        if(!service.canUndo())return;
        service.undo();
        // Undo may remove the task being edited. Keep the typed text as a new one.
        if(editor.handle()&&editing()) {try {repository.get(editing());}catch(const std::exception&){editor.clear();}}
        afterChange();
    }
    // Tools --------------------------------------------------------------------------------
    void openTool(int id) {
        HWND parent=notch.prepare(window);HWND focus=nullptr;
        switch(id) {
        case FeatureFocus:openFocus(0,L"");break;
        case OpenStopwatch:focus=stopwatch.show(parent);notch.showTool(stopwatch.handle(),focus,id);break;
        case OpenPrayer:focus=prayers.show(parent);notch.showTool(prayers.handle(),focus,id);break;
        case OpenPower:focus=powerWindow.show(parent);notch.showTool(powerWindow.handle(),focus,id);break;
        case OpenShelf:focus=shelf.show(parent);notch.showTool(shelf.handle(),focus,id);break;
        case OpenLocalCalendar:showCalendar(false);break;
        case FeatureSettings:focus=general.show(parent);notch.showTool(general.handle(),focus,id);break;
        case OpenNotchSettings:focus=notchSettings.show(parent);notch.showTool(notchSettings.handle(),focus,id);break;
        case OpenReminderSettings:focus=reminderSettings.show(parent);notch.showTool(reminderSettings.handle(),focus,id);break;
        case OpenDataSettings:focus=dataSettings.show(parent);notch.showTool(dataSettings.handle(),focus,id);break;
        case About:focus=about.show(parent);notch.showTool(about.handle(),focus,id);break;
        }
    }
    void openFocus(TaskId task,const std::wstring& title) {
        HWND parent=notch.prepare(window);focusWindow.prepare(task,title);
        HWND focus=focusWindow.show(parent);notch.showTool(focusWindow.handle(),focus,FeatureFocus);
    }
    // Choosing a time returns to the editor, or starts a new task with it.
    void showCalendar(bool fromEditor) {
        SYSTEMTIME initial{};
        if(fromEditor)initial=editor.when();
        else {GetLocalTime(&initial);if(initial.wHour<23){++initial.wHour;initial.wMinute=initial.wSecond=0;}} // a task for today starts with the next hour
        HWND parent=notch.prepare(window);pickingDate=fromEditor;
        HWND focus=localCalendar.show(parent,initial,[this](SYSTEMTIME value) {
            value.wMilliseconds=0;
            if(pickingDate){editor.setWhen(value);return;} // notchToolClosed shows the editor again
            notchCompose(NewTask(L"",taskTimeFromLocal(value)));
        },!fromEditor);
        notch.showTool(localCalendar.handle(),focus,fromEditor?0:OpenLocalCalendar);
    }
    void showEditor(HWND focus) {
        notch.showTool(editor.handle(),focus,0);
    }
    TaskId editing() const {return editor.task();}
    bool notchResume() override {
        if(!editor.handle()||!editor.unsaved())return false;
        showEditor(editor.resume());return true;
    }
    bool keepUnsaved() {
        if(!notchResume())return false;
        editor.fail(L"Finish this task first. Save it, or choose Cancel to discard it.");return true;
    }
    bool notchCompose(const NewTask& task) override {
        HWND parent=notch.prepare(window);
        if(keepUnsaved())return false;
        TaskDraft draft;draft.title=task.title;draft.dueAt=task.dueAt;draft.reminderMinutes=task.reminderMinutes;draft.starred=task.starred;draft.repeat=task.repeat;
        showEditor(editor.show(parent,draft));return true;
    }
    void notchOpenTask(TaskId id) override {
        HWND parent=notch.prepare(window);
        if(keepUnsaved())return;
        Task task=repository.get(id);TaskDraft draft;
        draft.id=id;draft.title=task.title;draft.dueAt=task.dueAt;draft.reminderMinutes=task.reminderMinutes;draft.repeat=task.repeat;
        draft.starred=task.starred;draft.completed=task.completed;draft.detail=addedDate(task);
        if(!task.completed&&task.snoozeUntil)draft.detail+=L"  \u00b7  Reminder snoozed until "+friendlyTaskTime(task.snoozeUntil,currentTime());
        else if(task.reminderDeliveredAt&&task.reminderMinutes>=0)draft.detail+=L"  \u00b7  Reminder delivered";
        showEditor(editor.show(parent,draft));
    }
    bool notchToolClosed(HWND tool) override {
        if(tool!=localCalendar.handle()||!pickingDate)return false;
        pickingDate=false;showEditor(editor.resume());return true;
    }
    void editorAction(EditorAction action) {
        TaskDraft draft=editor.draft();
        switch(action) {
        case EditorAction::Calendar:showCalendar(true);return;
        case EditorAction::Save: {
            NewTask value(draft.title,draft.dueAt,draft.reminderMinutes,draft.starred,draft.repeat);
            if(draft.id)service.edit(draft.id,value);else service.add(value);
            editor.settle();guard([&]{afterChange();});break;} // saved: from here on, never repeat the write
        case EditorAction::Delete:service.remove(draft.id);editor.settle();guard([&]{afterChange();});break;
        case EditorAction::Complete: {
            if(editor.unsaved()){editor.fail(L"Save or cancel your changes first.");return;}
            editor.settle();notchComplete(draft.id);break;}
        case EditorAction::Focus:
            if(editor.unsaved()){editor.fail(L"Save or cancel your changes first.");return;}
            editor.settle();openFocus(draft.id,draft.title);return;
        }
        auto said=status;bool wrong=failed;status.clear();
        notch.showTasks(window);
        if(!said.empty())notice(said,wrong);
    }
    void notchOpenActivity(NotchActivity activity) override {
        switch(activity) {
        case NotchActivity::Stopwatch:openTool(OpenStopwatch);break;
        case NotchActivity::Focus:case NotchActivity::Break:case NotchActivity::FocusPrompt:openTool(FeatureFocus);break;
        case NotchActivity::Power:openTool(OpenPower);break;
        case NotchActivity::Prayer:openTool(OpenPrayer);break;
        case NotchActivity::Audio:case NotchActivity::Video:case NotchActivity::MediaPaused:notchMedia(MediaCommand::Toggle);break;
        case NotchActivity::Shelved:openTool(OpenShelf);break;
        case NotchActivity::Due:if(nearestDue.id)notchOpenTask(nearestDue.id);break;
        default:break;
        }
    }
    void notchOpenExtra(int id) override {guard([&]{extras.open(id);});}
    // Companion features ------------------------------------------------------------------
    HWND extrasParent() override {return notch.prepare(window);}
    void extrasShow(HWND tool,HWND focus,int feature,bool keepOpen) override {notch.showTool(tool,focus,feature,keepOpen);}
    void extrasNotice(const std::wstring& text,bool error) override {notice(text,error);}
    CardStack& extrasCards() override {return cards;}
    void extrasChanged() override {notch.refresh();}
    void extrasShelve(const std::vector<std::wstring>& paths) override {notchShelve(paths);}
    void extrasExit() override {notchExit();}
    void extrasRun(int id) override {extras.run(id,POINT{});}
    void notchMedia(MediaCommand command) override {
        if(!options.readMedia)return;
        media.send(command);mediaClock.keep(GetTickCount64());
    }
    // Dropped while the notch is closed, the files are confirmed in the notch. Open, the shelf shows them.
    void notchShelve(const std::vector<std::wstring>& paths) override {
        int kept=shelf.add(paths);
        if(!kept){notice(L"Only files and folders can go on the shelf.",true);return;}
        if(notch.open()){openTool(OpenShelf);return;}
        shelvedCount=kept;shelvedUntil=GetTickCount64()+2500;notch.tick();
    }
    bool notchFollowsScreen() override {return settings.notchFollow;}
    bool notchStepsAside() override {return settings.notchAside;}
    bool notchOpensOnHover() override {return settings.notchHover;}
    FocusTimer& notchFocus() override {return focusTimer;}
    void notchFocusTask(TaskId id,const std::wstring& title) override {openFocus(id,title);}
    FocusDay focusDay() {
        auto today=localDate();
        if(today!=focusDate){focusToday=repository.focusDay(today);focusDate=today;}
        return focusToday;
    }
    void startFocus(TaskId id,const std::wstring& title,const FocusDurations& durations) {
        focusTimer.start(id,title,durations,GetTickCount64());cards.close(L"focus");
        auto now=focusTimer.durations();
        if(now.focus!=settings.focus.focus||now.rest!=settings.focus.rest||now.longRest!=settings.focus.longRest) {
            settings.focus=now;guard([&]{settings.save();});
        }
        notch.tick();
    }
    void focusChanged() {cards.close(L"focus");notch.tick();focusWindow.update();}
    // Posted, because exiting destroys the notch and the button that was clicked.
    void notchExit() override {PostMessageW(window,WM_COMMAND,askToExitCommand,0);}
    void notchHide() override {setNotch(false);notice(L"The notch is hidden. Click the Perch icon near the clock to open it.");}
    void setNotch(bool on) {
        if(!on&&!tray.active()&&!tray.add(window))throw std::runtime_error("The tray icon is not available, so the notch must stay visible.");
        settings.notch=on;notch.enable(on,window);settings.save();
    }
    // Dialogs open over the notch. Without one they appear in the middle of the screen.
    HWND dialogOwner() const {HWND owner=notch.handle();return owner&&IsWindowVisible(owner)?owner:nullptr;}
    bool translate(MSG& message) {
        if(cards.translate(message))return true;
        if(message.message==WM_KEYDOWN&&!ui::droppedDown(GetFocus())) {
            bool ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0,shift=(GetKeyState(VK_SHIFT)&0x8000)!=0;
            if(ctrl&&shift&&message.wParam=='T'){openTool(OpenStopwatch);return true;}
            if(ctrl&&shift&&message.wParam=='N'){notch.capture(window);return true;}
            if(ctrl&&shift&&message.wParam=='R'){cards.focusFirst();return true;}
            if(ctrl&&!shift&&message.wParam=='N'){notchCompose(NewTask());return true;}
            if(ctrl&&!shift&&(message.wParam=='K'||message.wParam=='F')){notch.showSearch(window);return true;}
        }
        // A tool sees its own keys first. Whatever it leaves moves the focus around the whole notch.
        if(editor.translate(message)||prayers.translate(message)||localCalendar.translate(message)||powerWindow.translate(message)||
           stopwatch.translate(message)||focusWindow.translate(message)||general.translate(message)||notchSettings.translate(message)||reminderSettings.translate(message)||
           dataSettings.translate(message)||about.translate(message)||exitQuestion.translate(message)||shelf.translate(message)||extras.translate(message))return true;
        return notch.translate(message);
    }
    // Tray, settings and data --------------------------------------------------------------
    void started() {
        refresh();prayers.restore();extras.start();
        bool reachable=tray.add(window);
        if(settings.shortcut&&!registerShortcut(settings.shortcut))
            notice(std::wstring(captureShortcuts()[settings.shortcut].name)+L" is used by another app. Choose another in Settings.",true);
        if(!reachable)settings.notch=true; // never run unreachable
        if(settings.notch)notch.enable(true,window);
        if(options.installed&&!settings.importOffered)offerImport();
        if(!startHidden)PostMessageW(window,restorePerchMessage,0,0);
        SetTimer(window,5,ui::LogoFrame,nullptr);
    }
    // The bird stays still when Windows animations are off, power is being saved, or a full-screen app or lock screen is in front.
    static bool logoMayFly() {
        SYSTEM_POWER_STATUS power{};QUERY_USER_NOTIFICATION_STATE state{};
        if(!ui::motionEnabled()||(GetSystemPowerStatus(&power)&&power.SystemStatusFlag))return false;
        return FAILED(SHQueryUserNotificationState(&state))||(state!=QUNS_NOT_PRESENT&&state!=QUNS_BUSY&&state!=QUNS_RUNNING_D3D_FULL_SCREEN&&state!=QUNS_PRESENTATION_MODE);
    }
    // One flight, a last frame at rest, then nothing until the next flight.
    void moveLogo() {
        if(!logoMoving){if(logoMayFly()){logoMoving=true;ui::flyLogo();SetTimer(window,5,ui::LogoFrame,nullptr);}return;}
        logoMoving=ui::logoFlying();
        constexpr double step=75; // Explorer redraws the tray for each picture, so it gets fewer than the notch
        auto frame=static_cast<std::size_t>(ui::logoTime()/step);
        tray.show(frame,[&]{return ui::brandIcon(GetSystemMetrics(SM_CXSMICON),frame*step);});notch.drawLogo();
        if(!logoMoving)SetTimer(window,5,static_cast<UINT>(ui::LogoCycle-ui::LogoFlight),nullptr);
    }
    bool registerShortcut(int choice) {
        if(hotkeyRegistered){UnregisterHotKey(window,captureHotkey);hotkeyRegistered=false;}
        if(choice<=0)return true;
        auto shortcut=captureShortcuts()[choice];
        hotkeyRegistered=RegisterHotKey(window,captureHotkey,shortcut.modifiers|0x4000 /* MOD_NOREPEAT */,shortcut.key)!=FALSE;
        return hotkeyRegistered;
    }
    void chooseShortcut(int choice) {
        if(choice<0||choice>=captureShortcutCount)return;
        if(!registerShortcut(choice)) {
            registerShortcut(settings.shortcut);
            throw std::runtime_error(toUtf8(std::wstring(captureShortcuts()[choice].name)+L" belongs to another app. Choose a different shortcut."));
        }
        settings.shortcut=choice;settings.save();
        notice(choice?std::wstring(L"Press ")+captureShortcuts()[choice].name+L" in any app to capture a task.":L"Global capture shortcut turned off.");
    }
    static std::wstring tandoneDatabase() {
        wchar_t path[MAX_PATH]{};
        if(FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,path)))return {};
        auto file=std::wstring(path)+L"\\Daylight\\tasks.db";
        return GetFileAttributesW(file.c_str())==INVALID_FILE_ATTRIBUTES?L"":file;
    }
    void offerImport() {
        auto source=tandoneDatabase();
        if(source.empty()||repository.counts().all)return;
        Card card;card.key=L"import";card.heading=L"Welcome to Perch";card.title=L"Bring your Tandone tasks?";
        card.body=L"Perch copies them into its own database. Tandone keeps its tasks.";
        card.actions={L"Copy tasks",L"Not now"};
        card.chosen=[this,source](int action){guard([&]{
            settings.importOffered=true;settings.save();
            if(action==0)importFrom(source);
        });};
        cards.show(std::move(card));
    }
    void offerStartup() {
        if(!options.installed||settings.startupOffered||!prayers.remindersEnabled()||cards.contains(L"import"))return;
        settings.startupOffered=true;settings.save();
        if(startup.enabled(currentExecutable()))return;
        Card card;card.key=L"startup";card.heading=L"Prayer reminders";card.title=L"Start Perch with Windows?";
        card.body=L"Reminders only appear while Perch is running.";card.actions={L"Start with Windows",L"Not now"};
        card.chosen=[this](int action){if(action==0)guard([&]{startup.set(true,currentExecutable());notice(L"Perch will start with Windows.");});};
        cards.show(std::move(card));
    }
    void importFrom(const std::wstring& source) {
        int added=repository.importTasks(source);refresh();
        notice(added?L"Copied "+dayapp::number(added)+(added==1?L" task.":L" tasks."):L"Every task in that file is already here.");
        std::wstring saved=settingsBesideBackup(source);
        if(GetFileAttributesW(saved.c_str())==INVALID_FILE_ATTRIBUTES)return;
        if(!ui::confirmMessage(window,L"Perch",L"Bring back its settings too?",
            L"Its theme, notch choices and dock programs replace the ones you have now, the next time Perch starts. A copy of your settings today is kept.",L"Bring them back"))return;
        if(CopyFileW(saved.c_str(),waitingSettings(dataDirectory).c_str(),FALSE))notice(L"Your saved settings come back the next time Perch starts.");
        else notice(L"Those settings could not be copied. Check that your data folder is writable.",true);
    }
    bool chooseFile(bool save,const wchar_t* title,const wchar_t* filter,const wchar_t* extension,std::wstring& path) {
        std::vector<wchar_t> buffer(32768);
        lstrcpynW(buffer.data(),path.c_str(),static_cast<int>(buffer.size()));
        OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=dialogOwner();
        dialog.lpstrFilter=filter;dialog.lpstrFile=buffer.data();dialog.nMaxFile=static_cast<DWORD>(buffer.size());
        dialog.lpstrTitle=title;dialog.lpstrDefExt=extension;
        dialog.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_HIDEREADONLY|(save?OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST:OFN_FILEMUSTEXIST);
        if(!(save?GetSaveFileNameW(&dialog):GetOpenFileNameW(&dialog)))return false;
        path=buffer.data();return true;
    }
    void backupData() {
        std::wstring path=L"Perch backup "+localDate()+L".db";
        if(!chooseFile(true,L"Back up tasks",L"Task database (*.db)\0*.db\0",L"db",path))return;
        repository.backup(path);backedUp=civil::gregorianDay(civilDate(localTaskTime(currentTime())));
        // The settings go beside it: the theme, the notch's choices, the dock's programs and their order.
        bool withSettings=CopyFileW((dataDirectory+L"\\settings.ini").c_str(),settingsBesideBackup(path).c_str(),FALSE)!=FALSE;
        notice(L"Backup saved to "+path+(withSettings?L", with your settings beside it.":L""));
    }
    void importData() {
        std::wstring path;
        if(!chooseFile(false,L"Import tasks from Perch or Tandone",L"Task database (*.db)\0*.db;*-backup\0All files\0*.*\0",L"db",path))return;
        importFrom(path);
    }
    void exportData() {
        std::wstring path=L"Perch tasks "+localDate()+L".csv";
        if(!chooseFile(true,L"Export tasks",L"Spreadsheet (*.csv)\0*.csv\0",L"csv",path))return;
        auto csv=repository.exportCsv();
        FILE* file=_wfopen(path.c_str(),L"wb");
        if(!file)throw std::runtime_error("Could not create that file. Choose another folder.");
        bool written=std::fwrite(csv.data(),1,csv.size(),file)==csv.size();
        if(std::fclose(file)||!written)throw std::runtime_error("Could not finish writing the export. Check free space and try again.");
        notice(L"Tasks exported to "+path);
    }
    // The tray icon's menu. Everything else is in the notch.
    void trayMenu(POINT point) {
        HMENU menu=CreatePopupMenu();if(!menu)return;
        AppendMenuW(menu,MF_STRING,OpenNotch,L"Open Perch");SetMenuDefaultItem(menu,OpenNotch,FALSE);
        AppendMenuW(menu,MF_STRING,QuickCapture,L"Quick capture");AppendMenuW(menu,MF_STRING,FeatureSettings,L"Settings");
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);AppendMenuW(menu,MF_STRING,ExitWindow,L"Exit Perch");
        SetForegroundWindow(window);
        int choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,point.x,point.y,0,window,nullptr);
        DestroyMenu(menu);PostMessageW(window,WM_NULL,0,0);
        settingsCommand(choice);
    }
    void settingsCommand(int choice) {
        switch(choice) {
        case OpenNotch:notch.showTasks(window);break;
        case QuickCapture:notch.capture(window);break;
        case FeatureSettings:openTool(FeatureSettings);break;
        case ToggleNotch:if(settings.notch)notchHide();else {setNotch(true);notice(L"The notch is at the top of this screen.");}break;
        case ToggleAdhan:{
            bool on=!prayers.adhanOn();
            if(!prayers.turnAdhan(on)){openTool(OpenPrayer);notice(L"Set your city to get prayer time reminders.");break;}
            notch.refresh();notice(on?L"Prayer time reminders are on.":L"Prayer time reminders are off.");break;}
        case ToggleKahf:
            if(!prayers.turnKahf(!prayers.kahfOn())){openTool(OpenPrayer);notice(L"Set your city to be reminded on Fridays.");break;}
            notice(prayers.kahfOn()?L"Perch reminds you of Surat Al-Kahf on Fridays.":L"No more reminders on Fridays.");break;
        case ToggleNotchPrayer:
            settings.notchPrayer=!settings.notchPrayer;settings.save();notch.refresh();
            if(settings.notchPrayer&&!prayers.remindersConfigured()){openTool(OpenPrayer);notice(L"Set your city to show the next prayer.");}
            break;
        case ToggleNotchMedia:settings.notchMedia=!settings.notchMedia;settings.save();notch.refresh();break;
        case ToggleNotchFollow:
            settings.notchFollow=!settings.notchFollow;settings.save();
            notice(settings.notchFollow?L"The notch moves to the screen you are using.":L"The notch stays on this screen.");break;
        case ToggleNotchHover:
            settings.notchHover=!settings.notchHover;settings.save();
            notice(settings.notchHover?L"Rest the pointer on the closed notch to open it. It closes when the pointer leaves.":L"The notch opens when you click it.");break;
        case ToggleNotchAside:
            settings.notchAside=!settings.notchAside;settings.save();notch.refresh();
            notice(settings.notchAside?L"The notch steps aside while a window covers it. Rest the pointer at the top edge to bring it back.":L"The notch stays above every window.");break;
        case AppearanceBase:case AppearanceBase+1:case AppearanceBase+2:case AppearanceBase+3:
            settings.appearance=choice-AppearanceBase;settings.save();applyAppearance();
            if(settings.appearance==3&&!(transparencyEffects()&&!highContrast()))
                notice(L"Glass shows once Windows' transparency effects are on and high contrast is off. Until then it looks like the dark theme.");
            break;
        case ToggleStartup:{
            auto executable=currentExecutable();bool on=!startup.enabled(executable);startup.set(on,executable);
            notice(on?L"Perch will start with Windows.":L"Perch will no longer start with Windows.");break;}
        case BackupCommand:backupData();break;
        case ImportCommand:importData();break;
        case ExportCommand:exportData();break;
        case OpenDataFolder:ShellExecuteW(nullptr,L"open",dataDirectory.c_str(),nullptr,nullptr,SW_SHOWNORMAL);break;
        case ExitWindow:PostMessageW(window,WM_COMMAND,askToExitCommand,0);break;
        }
    }
    static BOOL CALLBACK announceTheme(HWND target,LPARAM) {SendMessageW(target,WM_SETTINGCHANGE,0,0);return TRUE;}
    void applyAppearance() {appearance()=settings.appearance;EnumThreadWindows(GetCurrentThreadId(),announceTheme,0);}
    void askToExit() {
        ExitQuestion::Losses losses;
        if(focusTimer.active())losses.running.push_back(L"a focus session");
        if(stopwatch.running())losses.running.push_back(L"the stopwatch");
        for(auto& one:extras.running())losses.running.push_back(one);
        if(powerWindow.scheduled())losses.scheduled=powerWindow.restart()?L"restart":L"shutdown";
        losses.unsaved=editor.handle()&&editor.unsaved();
        if(losses.any()) {
            HWND parent=notch.prepare(window);exitQuestion.prepare(std::move(losses));
            HWND focus=exitQuestion.show(parent);notch.showTool(exitQuestion.handle(),focus,0);return;
        }
        exitNow();
    }
    void exitNow() {powerWindow.cancelForExit();DestroyWindow(window);}
    LRESULT dispatch(UINT message,WPARAM w,LPARAM l) {
        if(taskbarCreated&&message==taskbarCreated){tray.shellRestarted();tray.add(window);return 0;}
        switch(message) {
        case WM_CREATE:
            if(options.synchronizeClock)googleClock.sync();
            if(!SetTimer(window,4,1000,nullptr))throw std::runtime_error("Could not start reminders and automatic clock synchronization.");
            started();return 0;
        case WM_SETTINGCHANGE:themeMenusNow();return 0;
        case WM_COMMAND:if(LOWORD(w)==exitPerchCommand)exitNow();else if(LOWORD(w)==askToExitCommand)askToExit();
            else if(LOWORD(w)==hideNotchCommand&&settings.notch)notchHide();return 0;
        case restorePerchMessage:notch.showTasks(window);return 0;
        case trayMessage:
            if(LOWORD(l)==NIN_SELECT||LOWORD(l)==NIN_KEYSELECT)notch.showTasks(window);
            else if(LOWORD(l)==WM_CONTEXTMENU){POINT point{};GetCursorPos(&point);trayMenu(point);}
            return 0;
        case WM_HOTKEY:if(w==captureHotkey)notch.capture(window);return 0;
        case WM_TIMER:
            if(w==2)checkReminder();
            else if(w==4)everySecond();
            else if(w==5)moveLogo();
            return 0;
        case WM_TIMECHANGE:refresh();if(options.synchronizeClock)googleClock.sync(ClockSync::Refresh);return 0;
        case WM_POWERBROADCAST:
            if(w==PBT_APMSUSPEND){focusTimer.pause(GetTickCount64());notch.tick();}
            // Windows tells only top-level windows about sleep. The power schedule is a panel.
            if(powerWindow.handle())SendMessageW(powerWindow.handle(),message,w,l);
            if(w==PBT_APMRESUMEAUTOMATIC){armReminder();if(options.synchronizeClock)googleClock.sync(ClockSync::Refresh);}return TRUE;
        case WM_CLOSE:notch.collapse(true);return 0;
        case WM_QUERYENDSESSION:return TRUE;
        case WM_ENDSESSION:if(w)exitNow();return 0;
        case WM_DESTROY:
            extras.stop();
            notch.enable(false,nullptr);cards.clear();prayers.stopAdhan();registerShortcut(0);tray.remove();
            for(UINT_PTR timer:{UINT_PTR(2),UINT_PTR(4),UINT_PTR(5)})KillTimer(window,timer);
            PostQuitMessage(0);return 0;
        }
        return DefWindowProcW(window,message,w,l);
    }
    static LRESULT CALLBACK procedure(HWND hwnd,UINT message,WPARAM w,LPARAM l) {
        auto self=reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        if(message==WM_NCCREATE){self=static_cast<Impl*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);self->window=hwnd;SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));}
        if(!self)return DefWindowProcW(hwnd,message,w,l);
        try{return self->dispatch(message,w,l);}
        catch(const std::exception& error){
            if(message==WM_CREATE){ui::showMessage(nullptr,L"Perch could not start",L"Could not open your tasks",fromUtf8(error.what()),true);return -1;}
            self->report(error);return 0;
        }
    }
};
MainWindow::MainWindow(SqliteRepository& repository,std::wstring directory,AppOptions options)
    :impl_(new Impl(repository,std::move(directory),options)){}
MainWindow::~MainWindow()=default;
HWND MainWindow::create(HINSTANCE instance,bool background) {
    impl_->startHidden=background;
    WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.lpfnWndProc=Impl::procedure;wc.hInstance=instance;
    wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));wc.lpszClassName=L"Perch.MainWindow";
    if(!RegisterClassExW(&wc))throw std::runtime_error("Could not register the Perch window.");
    // A normal top-level window, so it receives taskbar, power, time and session messages.
    POINT origin{0,0};MONITORINFO display{};display.cbSize=sizeof(display);GetMonitorInfoW(MonitorFromPoint(origin,MONITOR_DEFAULTTOPRIMARY),&display);
    HWND window=CreateWindowExW(WS_EX_TOOLWINDOW,wc.lpszClassName,L"Perch",WS_POPUP,display.rcWork.left,display.rcWork.top,1,1,nullptr,nullptr,instance,impl_.get());
    if(!window)throw std::runtime_error("Could not start Perch.");
    return window;
}
bool MainWindow::translate(MSG& message) {
    try {return impl_->translate(message);} catch(const std::exception& error){impl_->report(error);return true;}
}
}
