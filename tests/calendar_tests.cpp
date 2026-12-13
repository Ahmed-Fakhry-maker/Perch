#include "../src/infrastructure/sqlite_repository.h"
#include "../src/infrastructure/calendar_json.h"
#include "../src/infrastructure/google_calendar_gateway.h"
#include "../src/application/calendar_sync_service.h"
#include "../src/application/task_service.h"
#include "../src/platform/google_credentials.h"
#include <iostream>
#include <deque>

using namespace dayapp;
namespace {
int checks=0;
void expect(bool ok,const char* name){++checks;if(!ok)throw std::runtime_error(name);}
template<class F> void rejects(F f,const char* name){bool threw=false;try{f();}catch(const std::exception&){threw=true;}expect(threw,name);}
struct Database {
    std::wstring path;
    Database(){wchar_t dir[MAX_PATH]{},name[MAX_PATH]{};GetTempPathW(MAX_PATH,dir);if(!GetTempFileNameW(dir,L"cal",0,name))throw std::runtime_error("Cannot create test database");path=name;}
    ~Database(){for(auto suffix:{L"",L"-journal",L"-wal",L"-shm"})DeleteFileW((path+suffix).c_str());}
};
void sql(const std::wstring& path,const char* text) {
    wchar_t folder[MAX_PATH]{};GetSystemDirectoryW(folder,MAX_PATH);HMODULE m=LoadLibraryW((std::wstring(folder)+L"\\winsqlite3.dll").c_str());
    if(!m)throw std::runtime_error("Cannot load fixture SQLite");
    auto open=reinterpret_cast<int(__stdcall*)(const void*,void**)>(GetProcAddress(m,"sqlite3_open16"));
    auto exec=reinterpret_cast<int(__stdcall*)(void*,const char*,void*,void*,char**)>(GetProcAddress(m,"sqlite3_exec"));
    auto close=reinterpret_cast<int(__stdcall*)(void*)>(GetProcAddress(m,"sqlite3_close"));
    void* db=nullptr;bool ok=open&&exec&&close&&open(path.c_str(),&db)==0;
    if(ok)ok=exec(db,text,nullptr,nullptr,nullptr)==0;
    if(db&&close)close(db);
    FreeLibrary(m);
    if(!ok)throw std::runtime_error("Calendar fixture SQL failed");
}
CalendarConnection connection(const wchar_t* subject=L"subject-a"){CalendarConnection c;c.subject=subject;c.email=L"test@example.invalid";c.calendarId=L"calendar@example.invalid";return c;}
void setup(SqliteRepository& r) {r.setCalendarClient(L"test.apps.googleusercontent.com",L"public-desktop-client-config");r.connectCalendar(connection());r.enableCalendar(true);}
GoogleHttpResponse response(unsigned status,const std::string& body="{}",const wchar_t* etag=L""){GoogleHttpResponse r;r.status=status;r.body=body;r.etag=etag;return r;}
struct FakeHttp {
    struct Call {std::wstring method,path,etag;std::string body;};
    std::deque<GoogleHttpResponse> replies;std::vector<Call> calls;
    GoogleHttpResponse operator()(const wchar_t* method,const std::wstring& path,const std::string& body,const std::wstring& etag) {
        calls.push_back({method,path,etag,body});
        if(replies.empty())throw std::runtime_error("Unexpected fake HTTP request");
        auto r=replies.front();replies.pop_front();return r;
    }
    CalendarResult run(const CalendarWork& work,std::int64_t now){return reconcileCalendarEvent(work,now,[this](const wchar_t* m,const std::wstring& p,const std::string& b,const std::wstring& e){return (*this)(m,p,b,e);});}
};
const std::int64_t now=1800000000,due=now+3600;
CalendarWork example() {
    CalendarWork w;w.subject=L"subject-a";w.databaseId=L"database";w.calendarId=L"calendar@example.invalid";w.eventId=L"0123456789abcdef0123456789abcdef";
    w.task.id=42;w.task.title=L"Review \"notes\" \\ \u0645\u0647\u0627\u0645 \U0001F331";w.task.dueAt=due;w.task.reminderMinutes=15;w.taskExists=true;w.revision=1;return w;
}
void mappingAndHttp() {
    std::string code;bool denied=false;
    expect(parseGoogleCallback("GET /oauth/callback?state=expected&code=a%2Bb HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n","expected",code,denied)&&code=="a+b"&&!denied,"Callback accepts matching state and decodes authorization code");
    expect(!parseGoogleCallback("GET /oauth/callback?state=wrong&code=abc HTTP/1.1\r\n\r\n","expected",code,denied),"Callback rejects mismatched state");
    expect(!parseGoogleCallback("GET /oauth/callback?state=expected&state=expected&code=abc HTTP/1.1\r\n\r\n","expected",code,denied),"Callback rejects duplicate parameters");
    expect(!parseGoogleCallback("GET /other?state=expected&code=abc HTTP/1.1\r\n\r\n","expected",code,denied),"Callback rejects other paths");
    expect(!parseGoogleCallback("POST /oauth/callback?state=expected&code=abc HTTP/1.1\r\n\r\n","expected",code,denied),"Callback requires GET");
    expect(!parseGoogleCallback("GET /oauth/callback?state=expected&code=%ZZ HTTP/1.1\r\n\r\n","expected",code,denied),"Callback rejects bad percent encoding");
    expect(!parseGoogleCallback("GET /oauth/callback?code=abc HTTP/1.1\r\n\r\n","expected",code,denied),"Callback requires state");
    expect(parseGoogleCallback("GET /oauth/callback?state=expected&error=access_denied HTTP/1.1\r\n\r\n","expected",code,denied)&&denied,"Callback handles declined consent");
    auto desktop=googleDesktopClient("{\"installed\":{\"client_id\":\"test.apps.googleusercontent.com\",\"client_secret\":\"public-config\"}}");
    expect(desktop.first==L"test.apps.googleusercontent.com"&&desktop.second==L"public-config","Desktop client config is imported");
    rejects([]{googleDesktopClient("{\"web\":{\"client_id\":\"test.apps.googleusercontent.com\"}}");},"Reject web client config");
    rejects([]{googleDesktopClient("{\"installed\":{\"client_id\":\"bad-host.example\"}}");},"Reject malformed Google client ID");
    auto w=example();auto json=parseCalendarJson(calendarEventJson(w,true));
    expect(fromUtf8(jsonText(json,"summary"))==w.task.title,"Unicode, quotes and backslashes survive JSON serialization");
    expect(jsonText(json,"id")==toUtf8(w.eventId),"Insert supplies a stable event ID");
    expect(jsonText(json.get("start"),"dateTime")==calendarUtc(due),"Event starts at due time, not reminder time");
    expect(jsonText(json.get("end"),"dateTime")==calendarUtc(due+900),"Event duration is 15 minutes");
    expect(jsonText(json,"transparency")=="transparent"&&jsonText(json,"visibility")=="private","Event is free and private");
    const auto& reminder=json.get("reminders");
    expect(!reminder.get("useDefault").get<bool>(),"Calendar default reminders are disabled");
    expect(reminder.get("overrides").get<picojson::array>()[0].get("minutes").get<double>()==15,"Reminder lead time is mapped exactly");
    expect(calendarOwnsEvent(json,w),"Private ownership markers identify this task");
    auto other=w;other.databaseId=L"other";expect(!calendarOwnsEvent(json,other),"Different database cannot adopt event");
    expect(!parseCalendarJson(calendarEventJson(w,false)).contains("id"),"Patch omits immutable event ID");
    for(int lead:{0,5,15,30,60,1440}) {w.task.reminderMinutes=lead;expect(parseCalendarJson(calendarEventJson(w,true)).get("reminders").get("overrides").get<picojson::array>()[0].get("minutes").get<double>()==lead,"Every supported reminder maps");}
    w=example();expect(calendarAction(w,due-900)==CalendarAction::Remove,"Already-passed reminder removes a known candidate");
    w.eventId.clear();expect(calendarAction(w,due-900)==CalendarAction::Skip,"Already-passed unexported task is skipped");
    expect(calendarSkipReason(w,due)==L"Reminder already passed","Skip has visible explanation");
    rejects([]{parseCalendarJson("{} garbage");},"Reject trailing JSON garbage");
    rejects([]{parseCalendarJson(std::string(33,'[')+std::string(33,']'));},"Bound JSON recursion");
    rejects([]{parseCalendarJson(std::string(1024*1024+1,' '));},"Bound response memory");
    expect(urlEncode("x+y /?&")=="x%2By%20%2F%3F%26","URL components are percent encoded");
    expect(base64Url(sha256("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk"))=="E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM","PKCE S256 matches RFC 7636 test vector");
    expect(base64Url(secureRandom(32)).size()==43,"PKCE verifier has sufficient entropy and length");
    expect(calendarRetrySeconds(1000,4)<=2564&&calendarRetrySeconds(0,0)==5,"Retry backoff is bounded");
    w=example();FakeHttp insert;insert.replies={response(200,"{}",L"etag1")};
    expect(insert.run(w,now).kind==CalendarResult::Kind::Published,"Fresh event is published");
    expect(insert.calls.size()==1&&insert.calls[0].method==L"POST","First publication uses one request");
    expect(insert.calls[0].path.find(L"%40")!=std::wstring::npos,"Calendar ID is encoded in REST path");
    FakeHttp duplicate;duplicate.replies={response(409),response(200,calendarEventJson(w,true),L"etag-old"),response(200,"{}",L"etag-new")};
    expect(duplicate.run(w,now).kind==CalendarResult::Kind::Published&&duplicate.calls.size()==3,"Lost insert response recovers using the same event ID");
    expect(duplicate.calls[2].method==L"PATCH"&&duplicate.calls[2].etag==L"etag-old","Duplicate recovery uses ownership and ETag");
    FakeHttp foreign;foreign.replies={response(409),response(200,"{}",L"etag")};
    expect(foreign.run(w,now).kind==CalendarResult::Kind::Attention&&foreign.calls.size()==2,"Never overwrite a foreign event after ID conflict");
    w.taskExists=false;FakeHttp foreignDelete;foreignDelete.replies={response(200,"{}",L"etag")};
    expect(foreignDelete.run(w,now).kind==CalendarResult::Kind::Attention&&foreignDelete.calls.size()==1&&foreignDelete.calls[0].method==L"GET","Never delete an unconfirmed foreign event");
    FakeHttp absent;absent.replies={response(404)};
    expect(absent.run(w,now).kind==CalendarResult::Kind::Removed&&absent.calls[0].method==L"GET","Uncertain insert cleanup handles missing event");
    w.remoteKnown=true;FakeHttp remove;remove.replies={response(404)};
    expect(remove.run(w,now).kind==CalendarResult::Kind::Removed&&remove.calls[0].method==L"DELETE","Delete is idempotent");
    w=example();w.remoteKnown=true;w.etag=L"old";FakeHttp conflict;
    conflict.replies={response(412),response(200,calendarEventJson(w,true),L"fresh"),response(200,"{}",L"new")};
    expect(conflict.run(w,now).kind==CalendarResult::Kind::Published&&conflict.calls.size()==3,"Concurrent remote edit is reconciled");
    expect(conflict.calls[0].etag==L"old"&&conflict.calls[2].etag==L"fresh","Conditional writes use the correct event versions");
    FakeHttp rate;auto limited=response(429);limited.retryAfter=120;rate.replies={limited};auto result=rate.run(w,now);
    expect(result.kind==CalendarResult::Kind::Retry&&result.retryAfter==120,"Rate limit honors Retry-After");
    FakeHttp rate403;rate403.replies={response(403,"{\"error\":{\"errors\":[{\"reason\":\"rateLimitExceeded\"}]}}")};
    expect(rate403.run(w,now).kind==CalendarResult::Kind::Retry,"Rate-limit 403 is retried");
    for(unsigned status:{400,403}) {FakeHttp rejected;rejected.replies={response(status)};expect(rejected.run(w,now).kind==CalendarResult::Kind::Attention,"Permanent errors need attention");}
    FakeHttp unauthorized;unauthorized.replies={response(401)};expect(unauthorized.run(w,now).kind==CalendarResult::Kind::Reconnect,"Invalid authorization pauses account");
    FakeHttp gone;gone.replies={response(410)};expect(gone.run(w,now).kind==CalendarResult::Kind::Missing,"Remote deletion waits for explicit republish");
    FakeHttp unavailable;unavailable.replies={response(503)};expect(unavailable.run(w,now).kind==CalendarResult::Kind::Retry,"Transient server error is retried");
    FakeHttp invalid;invalid.replies={response(200,"invalid")};expect(invalid.run(w,now).kind==CalendarResult::Kind::Attention,"Malformed Calendar response is visible");
}
void persistence() {
    Database db;TaskId id=0;std::wstring databaseId,eventId;
    {
        SqliteRepository r(db.path);TaskService tasks(r);databaseId=r.calendarConfig().databaseId;
        expect(databaseId.size()==32&&r.calendarPendingCount()==0,"Fresh schema has stable identity and no work");
        auto t=tasks.add(L"Before connection",due,15);id=t.id;
        expect(r.calendarTaskStatus(id).empty(),"Offline-only tasks do not allocate sync rows");
        setup(r);expect(r.seedCalendar(1)==false,"Existing-task scan is bounded");expect(r.seedCalendar(1),"Seed completes on next batch");
        expect(r.calendarEligibleCount(now)==1,"Publishing opt-in counts eligible tasks");
        expect(r.calendarPendingCount()==1,"Connect queues an existing scheduled task");
        CalendarWork first;expect(r.nextCalendarWork(now,first),"Ready task is selected");eventId=first.eventId;
        expect(eventId.size()==32&&!first.remoteKnown,"Event ID is persisted before networking");
        tasks.rename(id,L"First edit");tasks.rename(id,L"Second edit");CalendarWork latest;r.nextCalendarWork(now,latest);
        expect(latest.revision==first.revision+2&&latest.eventId==eventId&&latest.task.title==L"Second edit","Rapid changes coalesce and preserve allocated ID");
        r.finishCalendarWork(first,{CalendarResult::Kind::Published,L"old",L"",0},now);
        expect(r.calendarTaskStatus(id)==L"Pending"&&r.nextCalendarWork(now,latest)&&latest.remoteKnown,"Stale success records side effect without acknowledging a newer edit");
        r.finishCalendarWork(latest,{CalendarResult::Kind::Published,L"new",L"",0},now);
        expect(!r.nextCalendarWork(now,latest)&&r.calendarPendingCount()==0,"Successful latest state is acknowledged");
        tasks.toggleStarred(id);r.markReminderDelivered(r.get(id),now);
        expect(r.calendarPendingCount()==0,"Starring and local reminder delivery do not enqueue requests");
        tasks.toggleCompleted(id);CalendarWork deletion;r.nextCalendarWork(now,deletion);
        expect(calendarAction(deletion,now)==CalendarAction::Remove,"Completion queues remote deletion");
        tasks.undo();r.finishCalendarWork(deletion,{CalendarResult::Kind::Removed,{},L"",0},now);CalendarWork reopened;
        expect(r.nextCalendarWork(now,reopened)&&reopened.eventId!=eventId&&!reopened.remoteKnown,"Undo during deletion creates a new event generation");
        eventId=reopened.eventId;
        r.finishCalendarWork(first,{CalendarResult::Kind::Published,L"stale",L"",0},now);
        CalendarWork current;r.nextCalendarWork(now,current);
        expect(current.eventId==eventId&&!current.remoteKnown,"Old generation cannot alter replacement mapping");
        r.finishCalendarWork(current,{CalendarResult::Kind::Retry,{},L"Offline",120},now);
        auto another=tasks.add(L"Do not hammer Google while offline",due,0);
        expect(!r.nextCalendarWork(now+1,current),"Connection cooldown also holds back other queued tasks");
        tasks.remove(another.id);
        expect(!r.nextCalendarWork(now+119,current)&&r.nextCalendarAttempt()>=now+120,"Retry deadline is persisted");
    }
    {
        SqliteRepository r(db.path);TaskService tasks(r);CalendarWork current;
        expect(r.calendarConfig().databaseId==databaseId,"Database identity survives restart");
        expect(r.nextCalendarWork(now+120,current)&&current.eventId==eventId&&current.attempts==1,"Uncertain request reuses ID after restart");
        r.finishCalendarWork(current,{CalendarResult::Kind::Attention,{},L"Invalid request",0},now+120);
        expect(!r.nextCalendarWork(now+10000,current)&&r.calendarPendingCount()==1,"Permanent item error is paused");
        r.retryCalendar();expect(r.nextCalendarWork(now+120,current),"Sync now retries paused work");
        r.finishCalendarWork(current,{CalendarResult::Kind::Published,L"etag",L"",0},now+120);
        tasks.rename(id,L"Detect removal");r.nextCalendarWork(now+120,current);
        r.finishCalendarWork(current,{CalendarResult::Kind::Missing,{},L"Deleted remotely",0},now+120);
        expect(!r.nextCalendarWork(now+120,current),"Remote deletion does not create a republish loop");
        r.retryCalendar();r.nextCalendarWork(now+120,current);
        expect(current.eventId!=eventId,"Explicit republish allocates a fresh ID");
        r.finishCalendarWork(current,{CalendarResult::Kind::Published,L"etag",L"",0},now+120);
        tasks.remove(id);r.nextCalendarWork(now+120,current);
        expect(!current.taskExists&&!current.eventId.empty(),"Delete retains mapping without storing another title");
        r.finishCalendarWork(current,{CalendarResult::Kind::Attention,{},L"Cleanup denied",0},now+120);
        expect(r.calendarAttentionSummary().find(L"Cleanup denied")!=std::wstring::npos,"Deleted-task cleanup errors remain visible in connection settings");
        r.retryCalendar();r.nextCalendarWork(now+120,current);
        r.finishCalendarWork(current,{CalendarResult::Kind::Removed,{},L"",0},now+120);
        tasks.undo();r.nextCalendarWork(now+120,current);expect(current.taskExists&&current.task.id==id,"Delete Undo restores task identity and queues new event");
        r.finishCalendarWork(current,{CalendarResult::Kind::Published,L"etag",L"",0},now+120);
        tasks.edit(id,L"Reminder disabled",due,-1);r.nextCalendarWork(now,current);
        expect(calendarAction(current,now)==CalendarAction::Remove,"Turning off reminder removes published event");
        r.finishCalendarWork(current,{CalendarResult::Kind::Removed,{},L"",0},now);
        auto missed=tasks.add(L"Already passed",now,0);CalendarWork unused;
        expect(!r.nextCalendarWork(now,unused)&&r.calendarTaskStatus(missed.id)==L"Reminder already passed","Past reminder is skipped without a remote request");
        tasks.edit(missed.id,L"Rescheduled",due,0);expect(r.nextCalendarWork(now,current),"Rescheduling makes a skipped task publishable");
        r.finishCalendarWork(current,{CalendarResult::Kind::Reconnect,{},L"Reconnect",0},now);
        expect(r.calendarConnection().blocked&&r.nextCalendarAttempt()==0,"Account authorization failure pauses dispatch");
        r.connectCalendar(connection());r.enableCalendar(true);while(!r.seedCalendar()){}
        expect(!r.calendarConnection().blocked&&r.nextCalendarWork(now,current),"Reconnect restores dispatch");
        auto before=r.count({});
        sql(db.path,"CREATE TRIGGER reject_calendar_insert BEFORE INSERT ON calendar_sync BEGIN SELECT RAISE(ABORT,'test failure');END;");
        rejects([&]{tasks.add(L"Atomic failure",due,0);},"Outbox failure rejects local task write");
        expect(r.count({})==before,"Task and sync intent roll back together");
        sql(db.path,"DROP TRIGGER reject_calendar_insert;");
        r.enableCalendar(false);expect(r.nextCalendarAttempt()==0&&!r.nextCalendarWork(now,current),"Paused publishing performs no work");
        r.connectCalendar(connection(L"subject-b"));r.enableCalendar(true);while(!r.seedCalendar(1)){}
        expect(r.nextCalendarWork(now,current)&&current.subject==L"subject-b","Account switch selects only new account work");
        r.connectCalendar(connection());r.enableCalendar(true);while(!r.seedCalendar()){}
        expect(r.nextCalendarWork(now,current)&&current.subject==L"subject-a","Reconnecting old account retains its own mappings");
        rejects([&]{r.setCalendarClient(L"other.apps.googleusercontent.com",L"");},"Changing OAuth app cannot strand existing calendars");
        rejects([&]{r.seedCalendar(1000);},"Seed batch size is bounded");
    }
    Database legacy;
    sql(legacy.path,"CREATE TABLE tasks(id INTEGER PRIMARY KEY AUTOINCREMENT,title TEXT NOT NULL,completed INTEGER NOT NULL DEFAULT 0,starred INTEGER NOT NULL DEFAULT 0,created_at INTEGER NOT NULL,updated_at INTEGER NOT NULL,due_at INTEGER NOT NULL DEFAULT 0,reminder_minutes INTEGER NOT NULL DEFAULT -1,reminder_delivered_at INTEGER NOT NULL DEFAULT 0);INSERT INTO tasks VALUES(42,'Retained',0,1,100,200,1800003600,15,1800000000);PRAGMA user_version=2;");
    {SqliteRepository r(legacy.path);auto t=r.get(42);expect(t.title==L"Retained"&&t.starred&&t.dueAt==due&&t.reminderDeliveredAt==now,"Schema 2 migration retains all task fields");expect(r.calendarConfig().databaseId.size()==32,"Schema 2 gains sync metadata");}
    DeleteFileW((legacy.path+L".v2-backup").c_str());
    Database large;
    {
        SqliteRepository r(large.path);TaskService tasks(r);for(int i=0;i<130;++i)tasks.add(L"Batch",due,0);setup(r);
        expect(!r.seedCalendar(64)&&r.calendarPendingCount()==64,"Large initial scan uses first bounded batch");
    }
    {
        SqliteRepository r(large.path);expect(!r.seedCalendar(64)&&r.calendarPendingCount()==128,"Seed cursor resumes after restart");
        expect(r.seedCalendar(64)&&r.calendarPendingCount()==130,"Seed covers tasks beyond UI page");
    }
}
struct FakeGateway:CalendarGateway {
    DWORD ui=0,worker=0;int publications=0;bool cancelled=false;
    CalendarConnection authorize(const CalendarConfig&,const CalendarConnection&)override{worker=GetCurrentThreadId();return connection();}
    CalendarResult synchronize(const CalendarConfig&,const CalendarWork&,std::int64_t)override{worker=GetCurrentThreadId();++publications;return {CalendarResult::Kind::Published,L"etag",{},0};}
    void disconnect(const CalendarConfig&,const CalendarConnection&)override{}
    void cancel()override{cancelled=true;}
    void reset()override{cancelled=false;}
    bool hasCredentials(const CalendarConfig&,const CalendarConnection& c)override{return !c.subject.empty();}
};
struct BlockingState {HANDLE entered=nullptr,release=nullptr;std::atomic<bool> cancelled{false};int cleanups=0;};
struct BlockingGateway:CalendarGateway {
    BlockingState& state;
    explicit BlockingGateway(BlockingState& s):state(s){}
    CalendarConnection authorize(const CalendarConfig&,const CalendarConnection&)override {
        SetEvent(state.entered);WaitForSingleObject(state.release,5000);
        if(state.cancelled.load())throw std::runtime_error("Sign-in cancelled");
        return connection();
    }
    CalendarResult synchronize(const CalendarConfig&,const CalendarWork&,std::int64_t)override{return {};}
    void disconnect(const CalendarConfig&,const CalendarConnection&)override{++state.cleanups;}
    void cancel()override{state.cancelled.store(true);SetEvent(state.release);}
    void reset()override{state.cancelled.store(false);ResetEvent(state.release);}
    bool hasCredentials(const CalendarConfig&,const CalendarConnection&)override{return false;}
};
void awaitCompletion(CalendarSyncService& service,HWND window) {
    DWORD start=GetTickCount();
    while(service.busy()&&static_cast<DWORD>(GetTickCount()-start)<5000) {
        MSG message{};if(PeekMessageW(&message,window,CalendarSyncService::completedMessage,CalendarSyncService::completedMessage,PM_REMOVE))service.completed();else Sleep(1);
    }
    expect(!service.busy(),"Worker completion reaches UI without blocking");
}
void worker() {
    Database db;SqliteRepository repository(db.path);TaskService tasks(repository);tasks.add(L"Worker test",currentTime()+3600,0);
    repository.setCalendarClient(L"test.apps.googleusercontent.com",L"");
    HWND window=CreateWindowExW(0,L"STATIC",L"Calendar test",0,0,0,0,0,HWND_MESSAGE,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!window)throw std::runtime_error("Cannot create worker test message window");
    {
        auto fake=new FakeGateway;fake->ui=GetCurrentThreadId();CalendarSyncService service(repository,std::unique_ptr<CalendarGateway>(fake));service.attach(window);
        service.connect();awaitCompletion(service,window);
        expect(service.signedIn()&&fake->worker!=fake->ui,"OAuth work runs on one worker thread");
        expect(!repository.calendarConnection().enabled,"Connect waits for explicit publishing opt-in");
        service.setEnabled(true);service.tick();awaitCompletion(service,window);
        expect(fake->publications==1&&repository.calendarPendingCount()==0,"Worker publishes and acknowledges task");
        service.disconnect();awaitCompletion(service,window);expect(!service.signedIn()&&!repository.calendarConnection().enabled,"Disconnect disables future publishing");
    }
    {
        BlockingState state;state.entered=CreateEventW(nullptr,TRUE,FALSE,nullptr);state.release=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        if(!state.entered||!state.release)throw std::runtime_error("Cannot create cancellation test events");
        {
            CalendarSyncService service(repository,std::unique_ptr<CalendarGateway>(new BlockingGateway(state)));service.attach(window);
            service.connect();expect(WaitForSingleObject(state.entered,1000)==WAIT_OBJECT_0,"Sign-in can wait independently of the UI thread");
            service.cancelConnect();awaitCompletion(service,window);
            expect(!service.signedIn()&&state.cancelled.load()&&state.cleanups==1,"Cancel before authorization completion cleans up partial setup");
        }
        ResetEvent(state.entered);DWORD start=GetTickCount();
        {
            CalendarSyncService service(repository,std::unique_ptr<CalendarGateway>(new BlockingGateway(state)));service.attach(window);service.connect();
            expect(WaitForSingleObject(state.entered,1000)==WAIT_OBJECT_0,"Shutdown fixture starts a waiting authorization");
        }
        expect(static_cast<DWORD>(GetTickCount()-start)<1500,"Shutdown cancels and joins the waiting worker promptly");
        CloseHandle(state.entered);CloseHandle(state.release);
    }
    DestroyWindow(window);
}
}
int main(){try{mappingAndHttp();persistence();worker();std::cout<<"PASS: "<<checks<<" Calendar checks (SQLite, fake HTTP, PKCE and real worker).\n";return 0;}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" Calendar checks: "<<e.what()<<"\n";return 1;}}
