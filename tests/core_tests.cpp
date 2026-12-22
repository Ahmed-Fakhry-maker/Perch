#include <cstring>
#include "../src/infrastructure/sqlite_repository.h"
#include "../src/application/task_service.h"
#include "../src/platform/task_time.h"
#include "../src/domain/stopwatch.h"
#include <iostream>
#include <functional>
#include <cstdio>

using namespace dayapp;
namespace {
int checks = 0;
void expect(bool condition, const char* message) {
    ++checks;
    if (!condition) throw std::runtime_error(message);
}
template<class F> void rejects(F function, const char* message) {
    bool thrown = false;
    try { function(); } catch(const std::exception&) { thrown = true; }
    expect(thrown, message);
}
struct TemporaryDatabase {
    std::wstring path;
    TemporaryDatabase() {
        wchar_t folder[MAX_PATH]{}; GetTempPathW(MAX_PATH, folder);
        wchar_t file[MAX_PATH]{};
        if (!GetTempFileNameW(folder, L"dlt", 0, file)) throw std::runtime_error("Cannot create a test database.");
        path = file;
    }
    ~TemporaryDatabase() { for(auto suffix:{L"",L"-journal",L"-wal",L"-shm"})DeleteFileW((path+suffix).c_str()); }
};
void fixture(const std::wstring& path, const char* sql) {
    wchar_t folder[MAX_PATH]{}; GetSystemDirectoryW(folder,MAX_PATH);
    HMODULE module=LoadLibraryW((std::wstring(folder)+L"\\winsqlite3.dll").c_str());
    if(!module) throw std::runtime_error("Cannot load SQLite for migration fixture.");
    auto open=reinterpret_cast<int(__stdcall*)(const void*,void**)>(GetProcAddress(module,"sqlite3_open16"));
    auto exec=reinterpret_cast<int(__stdcall*)(void*,const char*,void*,void*,char**)>(GetProcAddress(module,"sqlite3_exec"));
    auto close=reinterpret_cast<int(__stdcall*)(void*)>(GetProcAddress(module,"sqlite3_close"));
    void* db=nullptr; bool ok=open&&exec&&close&&open(path.c_str(),&db)==0;
    if(ok) ok=exec(db,sql,nullptr,nullptr,nullptr)==0;
    if(db&&close) close(db);
    FreeLibrary(module);
    if(!ok) throw std::runtime_error("Cannot create migration fixture.");
}
}
int main() {
    try {
        {
            Stopwatch watch;
            expect(!watch.running() && watch.elapsed(1000)==0,"Stopwatch starts idle");
            expect(!watch.lap(1000),"Cannot record a lap before starting");
            watch.start(1000); watch.start(1100);
            expect(watch.elapsed(2234)==1234,"Repeated start does not restart the clock");
            expect(watch.lap(2234) && watch.lapTime(0)==1234,"First lap equals first split");
            watch.pause(2500);
            expect(!watch.running() && watch.elapsed(9000)==1500,"Pause freezes elapsed time");
            watch.pause(9500);
            expect(watch.elapsed(10000)==1500,"Repeated pause retains elapsed time");
            expect(!watch.lap(10000),"Cannot record laps while paused");
            watch.start(12000);
            expect(watch.elapsed(12500)==2000,"Resume excludes paused duration");
            watch.lap(12500);
            expect(watch.lapTime(1)==766 && watch.splits()[1]==2000,"Laps exclude pauses and splits remain cumulative");
            expect(watch.currentLap(12600)==100,"Current lap starts after last split");
            expect(watch.elapsed(12000+3ULL*86400000)==1500+3ULL*86400000,"Timing survives multiple days without daily wrapping");
            expect(stopwatchTime(3723456)==L"01:02:03.45","Stopwatch displays hours, minutes, seconds and centiseconds");
            expect(stopwatchTime(360000000)==L"100:00:00.00","Stopwatch hours do not wrap at 24 or 100");
            watch.reset();
            expect(!watch.running() && watch.elapsed(20000)==0 && watch.splits().empty(),"Reset clears timing and all laps");
            watch.start(30000);
            bool acceptedAllLaps=true;
            for(std::size_t i=0;i<Stopwatch::maxLaps;++i) acceptedAllLaps=watch.lap(30001+i)&&acceptedAllLaps;
            expect(acceptedAllLaps,"All 1,000 laps within bounded capacity are accepted");
            expect(!watch.lap(50000) && watch.splits().size()==Stopwatch::maxLaps,"Lap capacity is bounded without losing existing laps");
            expect(watch.running() && watch.elapsed(51000)==21000,"Timer continues after lap capacity is reached");
        }
        expect(validatedTitle(L"  Take a walk\t") == L"Take a walk", "Trim surrounding whitespace");
        rejects([] { validatedTitle(L" \t\n"); }, "Reject blank titles");
        rejects([] { validatedTitle(std::wstring(241, L'a')); }, "Reject overlong titles");
        rejects([] { validatedTitle(L"first\nsecond"); }, "Reject embedded line breaks");
        rejects([] { validatedTitle(std::wstring(L"x\0y", 3)); }, "Reject embedded null characters");
        expect(validatedTitle(std::wstring(240, L'x')).size() == 240, "Allow the exact title length limit");
        rejects([] { validatedTitle(L"\u00a0\u2003\u3000"); }, "Reject Unicode whitespace-only titles");
        TemporaryDatabase temporary;
        TaskId persistent = 0;
        {
            SqliteRepository repository(temporary.path); TaskService tasks(repository);
            expect(repository.count({}) == 0, "New database is empty");
            rejects([&] { tasks.add(L" "); }, "Service validates before persistence");
            expect(!tasks.canUndo(), "Failed addition does not create undo");
            Task first = tasks.add(L"  Read a chapter  "); persistent = first.id;
            expect(repository.get(first.id).title == L"Read a chapter", "Save a trimmed title");
            expect(repository.count({}) == 1, "Inserted task is counted");
            tasks.undo(); expect(repository.count({}) == 0, "Undo an addition");
            first = tasks.add(L"Read a chapter"); persistent=first.id;
            tasks.toggleCompleted(first.id);
            expect(repository.get(first.id).completed, "Complete a task");
            expect(repository.count({Filter::Completed, L""}) == 1, "Completed filter");
            tasks.undo(); expect(!repository.get(first.id).completed, "Undo completion");
            tasks.toggleStarred(first.id);
            expect(repository.count({Filter::Important,L""}) == 1, "Important filter");
            tasks.toggleCompleted(first.id);
            expect(repository.count({Filter::Important,L""}) == 0, "Completed important tasks leave important view");
            tasks.undo(); tasks.rename(first.id,L"Read two chapters");
            tasks.undo(); expect(repository.get(first.id).title == L"Read a chapter", "Undo a rename");
            tasks.remove(first.id); expect(repository.count({}) == 0, "Delete a task");
            tasks.undo(); expect(repository.get(first.id).id == first.id, "Undo deletion restores stable ID");
            expect(repository.get(first.id).starred, "Undo deletion restores flags");
            expect(!tasks.canUndo(), "Undo history is bounded to one change");
            tasks.undo(); expect(repository.count({}) == 1, "An empty undo is harmless");
            Task unicode = tasks.add(L"\u0645\u0631\u0627\u062c\u0639\u0629 \u0627\u0644\u0645\u0647\u0627\u0645 \U0001F331");
            expect(repository.get(unicode.id).title == unicode.title, "Arabic and emoji round-trip");
            expect(repository.count({Filter::All,L"\u0645\u0631\u0627\u062c\u0639\u0629"}) == 1, "Unicode search");
            tasks.add(L"100% ready_under\\path"); tasks.add(L"1000 readyXunderXpath");
            expect(repository.count({Filter::All,L"%"}) == 1, "Search treats percent literally");
            expect(repository.count({Filter::All,L"_"}) == 1, "Search treats underscore literally");
            expect(repository.count({Filter::All,L"\\"}) == 1, "Search treats backslash literally");
            expect(repository.count({Filter::All,L"' OR 1=1 --"}) == 0, "Search binds SQL safely");
            Task markup = tasks.add(L"<script>alert('hello')</script>");
            expect(repository.get(markup.id).title == markup.title, "Markup is plain text");
            auto page = repository.page({},0,2);
            expect(page.size() == 2 && page[0].id == first.id, "Pages are bounded and important tasks sort first");
            auto next = repository.page({},2,2);
            expect(next.size() == 2 && next[0].id != page[0].id, "Pagination advances");
            rejects([&] { repository.page({},0,257); }, "Prevent unbounded pages");
            rejects([&] { repository.get(999999); }, "Missing task reports an error");
            auto counts = repository.counts();
            expect(counts.all == 5 && counts.active == 5 && counts.important == 1 && counts.completed == 0, "Aggregate counts agree");
            tasks.rename(first.id,L"Survives reopening");
            rejects([&] { tasks.rename(first.id,L" "); }, "Reject invalid rename");
            expect(repository.get(first.id).title == L"Survives reopening", "Invalid rename preserves the original");
            tasks.undo(); expect(repository.get(first.id).title == L"Read a chapter", "Failed edit preserves previous valid undo");
            tasks.rename(first.id,L"Survives reopening");
        }
        {
            SqliteRepository reopened(temporary.path);
            expect(reopened.get(persistent).title == L"Survives reopening", "Data survives closing and reopening");
            expect(reopened.count({}) == 5, "Reopening does not reset data");
        }
        TemporaryDatabase scheduling;
        const std::int64_t due=1800000000;
        TaskId scheduledId=0;
        {
            SqliteRepository repository(scheduling.path); TaskService tasks(repository);
            Task plain=tasks.add(L"No schedule");
            expect(plain.dueAt==0 && plain.reminderMinutes==-1, "Task time and reminder are optional");
            expect(repository.nextReminderAt()==0, "No timer needed for unscheduled tasks");
            rejects([&] { tasks.add(L"No time",0,5); }, "A reminder requires a time");
            rejects([&] { tasks.add(L"Bad time",-1); }, "Negative task time is rejected");
            rejects([&] { tasks.add(L"Too far",32503680000LL); }, "Dates beyond supported range are rejected");
            rejects([&] { tasks.add(L"Bad reminder",due,7); }, "Invalid reminder offsets are rejected");
            Task scheduled=tasks.add(L"Scheduled",due,15); scheduledId=scheduled.id;
            expect(scheduled.dueAt==due && scheduled.reminderMinutes==15, "Schedule saved atomically on add");
            expect(repository.nextReminderAt()==due-900, "Next reminder accounts for lead time");
            expect(repository.dueReminders(due-901,1).empty(), "Reminder does not fire early");
            auto pending=repository.dueReminders(due-900,1);
            expect(pending.size()==1 && pending[0].id==scheduled.id, "Reminder fires at exact boundary");
            expect(repository.page({},0,128)[0].dueAt==due, "Paged rows include their schedule");
            repository.markReminderDelivered(scheduled,due-900);
            expect(repository.dueReminders(due,1).empty(), "Delivered reminders do not repeat");
            expect(repository.get(scheduled.id).reminderDeliveredAt==due-900, "Delivery acknowledgement persists");
            // Undo retains the snapshot from before the notification was delivered.
            tasks.undo(); expect(repository.count({})==1, "Undo scheduled addition removes its reminder too");
            scheduled=tasks.add(L"Scheduled",due,15); scheduledId=scheduled.id;
            tasks.rename(scheduled.id,L"Renamed");
            repository.markReminderDelivered(scheduled,due-900);
            tasks.undo();
            expect(repository.dueReminders(due,1).empty(), "Unrelated undo cannot redeliver an acknowledged reminder");
            tasks.edit(scheduled.id,L"New time",due+3600,5);
            expect(repository.get(scheduled.id).reminderDeliveredAt==0, "Changing time rearms reminder");
            repository.markReminderDelivered(scheduled,due);
            expect(repository.get(scheduled.id).reminderDeliveredAt==0, "Stale acknowledgement cannot dismiss a changed reminder");
            tasks.undo(); expect(repository.get(scheduled.id).dueAt==due, "Undo restores previous task time");
            expect(repository.dueReminders(due,1).empty(), "Undoing a time change does not replay an answered reminder");
            tasks.edit(scheduled.id,L"Renamed",due+60,15); tasks.edit(scheduled.id,L"Renamed",due,15);
            tasks.toggleCompleted(scheduled.id);
            expect(repository.dueReminders(due+10000,1).empty(), "Completed tasks never trigger reminders");
            tasks.undo(); expect(repository.dueReminders(due+10000,1).size()==1, "Reopening an undelivered task restores its reminder");
            tasks.remove(scheduled.id);
            expect(repository.dueReminders(due+10000,1).empty(), "Deleted task cannot notify");
            tasks.undo(); expect(repository.get(scheduled.id).reminderMinutes==15, "Undo deletion restores schedule");
            {Task before=repository.get(scheduled.id);tasks.edit(scheduled.id,NewTask(L"All at once",due+60,15,!before.starred));
            Task after=repository.get(scheduled.id);expect(after.starred!=before.starred&&after.dueAt==due+60&&after.title==L"All at once","Every field changes in one edit");
            tasks.undo();after=repository.get(scheduled.id);expect(after.starred==before.starred&&after.dueAt==before.dueAt&&after.title==before.title,"One undo restores every field");}
            tasks.edit(scheduled.id,L"No reminder",due,-1);
            expect(repository.dueReminders(due+10000,1).empty(), "Task time can be retained with reminders off");
            tasks.edit(scheduled.id,L"No time",0,-1);
            expect(repository.get(scheduled.id).dueAt==0, "Task time can be cleared");
            tasks.undo(); expect(repository.get(scheduled.id).dueAt==due, "Undo clearing a time restores it");
            tasks.edit(scheduled.id,L"At task time",due,0);
            expect(repository.dueReminders(due-1,1).empty() && repository.dueReminders(due,1).size()==1, "At-time reminder boundary");
            for(int lead : {5,15,30,60,1440}) {
                tasks.edit(scheduled.id,L"Lead time",due,lead);
                expect(repository.nextReminderAt()==due-lead*60, "Every supported reminder lead time schedules correctly");
            }
            tasks.add(L"Also due",due,0);
            expect(repository.dueReminders(due,1).size()==1, "Simultaneous reminders remain bounded");
            expect(repository.dueReminders(due,256).size()==2, "Every due task is found independently of current view");
            rejects([&] { repository.dueReminders(due,257); }, "Reminder reads cannot grow unbounded");
            rejects([&] { repository.dueReminders(due,0); }, "Empty reminder batch is rejected");
            rejects([&] { tasks.edit(scheduled.id,L"Invalid",0,0); }, "Invalid schedule edit is rejected");
            expect(repository.get(scheduled.id).reminderMinutes==1440, "Invalid edit preserves saved schedule");
            repository.markReminderDelivered(repository.get(scheduled.id),due);
        }
        {
            SqliteRepository reopened(scheduling.path);
            Task task=reopened.get(scheduledId);
            expect(task.dueAt==due && task.reminderMinutes==1440, "Schedule survives restart");
            expect(task.reminderDeliveredAt==due, "Delivered state survives restart");
            auto missed=reopened.dueReminders(due+10000,256);
            expect(missed.size()==1 && missed[0].id!=scheduledId, "Only missed undelivered reminders catch up after restart");
        }
        TemporaryDatabase legacy;
        fixture(legacy.path,"CREATE TABLE tasks(id INTEGER PRIMARY KEY AUTOINCREMENT,title TEXT NOT NULL,completed INTEGER NOT NULL DEFAULT 0,starred INTEGER NOT NULL DEFAULT 0,created_at INTEGER NOT NULL,updated_at INTEGER NOT NULL);CREATE INDEX tasks_order ON tasks(completed,starred DESC,id DESC);INSERT INTO tasks VALUES(42,'Old task',1,1,100,200);PRAGMA user_version=1;");
        {
            SqliteRepository upgraded(legacy.path); Task task=upgraded.get(42);
            expect(task.title==L"Old task" && task.completed && task.starred && task.createdAt==100 && task.updatedAt==200, "Version 1 migration preserves existing task data");
            expect(task.dueAt==0 && task.reminderMinutes==-1, "Existing tasks receive optional scheduling defaults");
            TaskService tasks(upgraded); tasks.edit(42,L"Migrated",due,30);
            expect(upgraded.get(42).dueAt==due, "Migrated database supports task scheduling");
        }
        auto backup=legacy.path+L".v1-backup";
        expect(GetFileAttributesW(backup.c_str())!=INVALID_FILE_ATTRIBUTES, "An upgrade keeps a copy of the old database");
        { SqliteRepository fromBackup(backup); expect(fromBackup.get(42).title==L"Old task", "The upgrade copy is usable"); }
        DeleteFileW(backup.c_str()); DeleteFileW((backup+L".v1-backup").c_str());
        { SqliteRepository reopened(legacy.path); expect(reopened.get(42).reminderMinutes==30, "Migration is idempotent on reopen"); }
        // The task table exactly as Tandone creates it at schema version 3.
        TemporaryDatabase tandone, perch;
        fixture(tandone.path,"CREATE TABLE tasks (id INTEGER PRIMARY KEY AUTOINCREMENT,title TEXT NOT NULL CHECK(length(title) BETWEEN 1 AND 240),completed INTEGER NOT NULL DEFAULT 0 CHECK(completed IN (0,1)),starred INTEGER NOT NULL DEFAULT 0 CHECK(starred IN (0,1)),created_at INTEGER NOT NULL,updated_at INTEGER NOT NULL, due_at INTEGER NOT NULL DEFAULT 0 CHECK(due_at BETWEEN 0 AND 32503679999), reminder_minutes INTEGER NOT NULL DEFAULT -1 CHECK(reminder_minutes IN (-1,0,5,15,30,60,1440)), reminder_delivered_at INTEGER NOT NULL DEFAULT 0);INSERT INTO tasks VALUES(7,'From Tandone',0,1,100,200,2200000000,15,0);INSERT INTO tasks VALUES(8,'Finished',1,0,100,200,0,-1,0);PRAGMA user_version=3;");
        {
            SqliteRepository target(perch.path);
            expect(target.importTasks(tandone.path)==2 && target.importTasks(tandone.path)==0, "Tandone tasks import once");
            auto imported=target.page(Query{},0,1).front();
            expect(imported.title==L"From Tandone" && imported.starred && imported.dueAt==2200000000LL && imported.reminderMinutes==15, "Import keeps the schedule and importance");
        }
        expect(GetFileAttributesW((tandone.path+L".v3-backup").c_str())==INVALID_FILE_ATTRIBUTES, "Import leaves the Tandone database at its own version");
        // Version 4 with the Google Calendar publishing tables and triggers that version 5 removes.
        TemporaryDatabase published;
        fixture(published.path,"CREATE TABLE tasks (id INTEGER PRIMARY KEY AUTOINCREMENT,title TEXT NOT NULL,completed INTEGER NOT NULL DEFAULT 0,starred INTEGER NOT NULL DEFAULT 0,created_at INTEGER NOT NULL,updated_at INTEGER NOT NULL,due_at INTEGER NOT NULL DEFAULT 0,reminder_minutes INTEGER NOT NULL DEFAULT -1,reminder_delivered_at INTEGER NOT NULL DEFAULT 0,snooze_until INTEGER NOT NULL DEFAULT 0,repeat_rule INTEGER NOT NULL DEFAULT 0);"
            "CREATE TABLE focus_days(day TEXT PRIMARY KEY,sessions INTEGER NOT NULL DEFAULT 0,minutes INTEGER NOT NULL DEFAULT 0);"
            "CREATE TABLE calendar_metadata(id INTEGER PRIMARY KEY,database_id TEXT NOT NULL);CREATE TABLE calendar_connections(subject TEXT PRIMARY KEY);CREATE TABLE calendar_sync(subject TEXT NOT NULL,task_id INTEGER NOT NULL,revision INTEGER NOT NULL DEFAULT 1);"
            "CREATE TRIGGER calendar_task_add AFTER INSERT ON tasks BEGIN UPDATE calendar_sync SET revision=revision+1 WHERE task_id=NEW.id;END;"
            "CREATE TRIGGER calendar_task_edit AFTER UPDATE ON tasks BEGIN UPDATE calendar_sync SET revision=revision+1 WHERE task_id=NEW.id;END;"
            "CREATE TRIGGER calendar_task_remove AFTER DELETE ON tasks BEGIN UPDATE calendar_sync SET revision=revision+1 WHERE task_id=OLD.id;END;"
            "INSERT INTO tasks(id,title,created_at,updated_at,due_at,reminder_minutes) VALUES(5,'Published',100,200,2200000000,15);INSERT INTO calendar_sync(subject,task_id) VALUES('me',5);PRAGMA user_version=4;");
        {
            SqliteRepository upgraded(published.path);
            expect(upgraded.get(5).title==L"Published" && upgraded.get(5).dueAt==2200000000LL, "Removing calendar publishing keeps tasks and schedules");
            upgraded.remove(5); auto added=upgraded.insert(L"After publishing"); Task edited=added; edited.title=L"Edited"; upgraded.update(edited);
            expect(upgraded.get(added.id).title==L"Edited", "Tasks change without the removed calendar tables");
        }
        auto publishedBackup=published.path+L".v4-backup";
        expect(GetFileAttributesW(publishedBackup.c_str())!=INVALID_FILE_ATTRIBUTES, "Removing calendar publishing keeps a copy of the version 4 database");
        DeleteFileW(publishedBackup.c_str());
        TemporaryDatabase newer;
        fixture(newer.path,"PRAGMA user_version=6;");
        rejects([&] { SqliteRepository unsupported(newer.path); }, "Reject newer unsupported database versions");
        SYSTEMTIME local{}; local.wYear=2045; local.wMonth=1; local.wDay=15; local.wHour=9; local.wMinute=30; local.wSecond=47;
        auto future=taskTimeFromLocal(local); auto roundTrip=localTaskTime(future);
        expect(roundTrip.wYear==2045 && roundTrip.wMonth==1 && roundTrip.wDay==15 && roundTrip.wHour==9 && roundTrip.wMinute==30, "Local task times round-trip beyond 2038 on x86");
        expect(roundTrip.wSecond==47,"Exact task time retains seconds");
        expect(formattedTaskTime(future)==L"2045-01-15  09:30:47", "Task display uses fixed Gregorian and 24-hour time");
        {
            SqliteRepository exact(legacy.path);TaskService tasks(exact);tasks.edit(42,L"Exact time",future,0);
        }
        { SqliteRepository exact(legacy.path);expect(exact.get(42).dueAt==future,"Exact seconds survive database reopen"); }
        {
            // Daily copies and recovery
            auto exists=[](const std::wstring& file){return GetFileAttributesW(file.c_str())!=INVALID_FILE_ATTRIBUTES;};
            TemporaryDatabase live;std::wstring folder=live.path+L"-copies",day=folder+L"\\tasks-2026-01-0";
            { SqliteRepository empty(live.path); }
            SqliteRepository::dailyBackup(live.path,folder,L"2026-01-01");
            expect(!exists(folder),"An empty list is not copied");
            {
                SqliteRepository open(live.path);open.insert(L"Kept task");
                for(int i=1;i<=9;++i)SqliteRepository::dailyBackup(live.path,folder,L"2026-01-0"+number(i));
                open.insert(L"Later task");SqliteRepository::dailyBackup(live.path,folder,L"2026-01-09");
            }
            expect(!exists(day+L"2.db")&&exists(day+L"3.db")&&exists(day+L"9.db"),"Seven daily copies are kept");
            expect(!SqliteRepository::damaged(live.path)&&!SqliteRepository::damaged(live.path+L"-none"),"Healthy and missing files are not damaged");
            for(const auto& file:{live.path,day+L"9.db"}) {
                HANDLE broken=CreateFileW(file.c_str(),GENERIC_WRITE,0,nullptr,OPEN_EXISTING,0,nullptr);DWORD written=0;char junk[4096];std::memset(junk,0x5a,sizeof(junk));
                WriteFile(broken,junk,sizeof(junk),&written,nullptr);CloseHandle(broken);
            }
            expect(SqliteRepository::damaged(live.path),"A damaged file is recognized");
            auto newest=SqliteRepository::newestBackup(folder);
            expect(newest==day+L"8.db","Recovery skips a damaged copy");
            auto kept=SqliteRepository::restoreBackup(live.path,newest);
            expect(exists(kept)&&exists(newest),"Recovery keeps the damaged file and the copy");
            { SqliteRepository restored(live.path);expect(restored.count(Query{})==1&&restored.page(Query{},0,1).front().title==L"Kept task","Recovery brings the tasks back"); }
            DeleteFileW(kept.c_str());for(int i=3;i<=9;++i)DeleteFileW((day+number(i)+L".db").c_str());RemoveDirectoryW(folder.c_str());
        }
        {
            // A copy made while changes are still only in the log contains them.
            TemporaryDatabase live,copy;SqliteRepository open(live.path);
            for(int i=0;i<1200;++i)open.insert(L"Burst "+number(i));
            open.backup(copy.path);SqliteRepository second(copy.path);
            expect(second.count(Query{})==1200,"A manual backup includes the latest changes");
        }
        std::cout << "PASS: " << checks << " core checks (real Windows SQLite).\n";
        return 0;
    } catch(const std::exception& error) { std::cerr << "FAIL after " << checks << " checks: " << error.what() << '\n'; return 1; }
}
