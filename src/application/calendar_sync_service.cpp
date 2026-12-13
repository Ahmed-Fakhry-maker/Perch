#include "calendar_sync_service.h"
#include "../platform/task_time.h"

namespace dayapp {
struct CalendarSyncService::Impl {
    enum class Operation {Connect,Sync,Disconnect};
    struct Job {Operation operation=Operation::Sync;CalendarConfig config;CalendarConnection connection;CalendarWork work;};
    struct Completion {Job job;CalendarConnection connection;CalendarResult result;std::wstring error;};
    CalendarSyncRepository& repository;
    std::unique_ptr<CalendarGateway> gateway;
    HWND owner=nullptr;
    HANDLE stop=nullptr,wake=nullptr,thread=nullptr;
    CRITICAL_SECTION lock;
    Job job;Completion completion;
    bool busy=false,connecting=false,signedIn=false,disconnectPending=false,cancelPending=false;
    DWORD changedAt=0;
    bool recentChange=false;
    std::wstring message;
    explicit Impl(CalendarSyncRepository& r,std::unique_ptr<CalendarGateway> g):repository(r),gateway(std::move(g)) {InitializeCriticalSection(&lock);}
    ~Impl() {
        if(owner)KillTimer(owner,CalendarSyncService::timerId);
        if(stop)SetEvent(stop);
        gateway->cancel();
        if(wake)SetEvent(wake);
        if(thread){WaitForSingleObject(thread,INFINITE);CloseHandle(thread);}
        if(stop)CloseHandle(stop);
        if(wake)CloseHandle(wake);
        DeleteCriticalSection(&lock);
    }
    static DWORD WINAPI run(void* data) {
        auto self=static_cast<Impl*>(data);HANDLE events[]={self->stop,self->wake};
        for(;;) {
            if(WaitForMultipleObjects(2,events,FALSE,INFINITE)!=WAIT_OBJECT_0+1)break;
            EnterCriticalSection(&self->lock);Job job=self->job;LeaveCriticalSection(&self->lock);
            Completion done;done.job=job;
            if(WaitForSingleObject(self->stop,0)==WAIT_OBJECT_0)break;
            try {
                if(job.operation==Operation::Connect)done.connection=self->gateway->authorize(job.config,job.connection);
                else if(job.operation==Operation::Disconnect)self->gateway->disconnect(job.config,job.connection);
                else done.result=self->gateway->synchronize(job.config,job.work,currentTime());
            } catch(const std::exception& e) {
                try {done.error=fromUtf8(e.what());}catch(...){done.error=L"Could not finish Google Calendar synchronization.";}
                if(job.operation==Operation::Connect) {
                    // Remove an authorization saved during a setup that did not complete.
                    try {self->gateway->disconnect(job.config,{});}catch(...){}
                }
                done.result={CalendarResult::Kind::Retry,{},done.error,0};
            } catch(...) {done.error=L"Could not finish Google Calendar synchronization.";done.result={CalendarResult::Kind::Retry,{},done.error,0};}
            if(WaitForSingleObject(self->stop,0)==WAIT_OBJECT_0&&job.operation==Operation::Connect) {
                try {self->gateway->disconnect(job.config,done.connection);}catch(...){}
            }
            EnterCriticalSection(&self->lock);self->completion=std::move(done);LeaveCriticalSection(&self->lock);
            if(WaitForSingleObject(self->stop,0)!=WAIT_OBJECT_0)PostMessageW(self->owner,CalendarSyncService::completedMessage,0,0);
        }
        return 0;
    }
    void submit(Job next) {
        if(busy)throw std::runtime_error("A Google Calendar operation is already running.");
        if(!thread) {
            if(!stop)stop=CreateEventW(nullptr,TRUE,FALSE,nullptr);
            if(!wake)wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
            if(!stop||!wake)throw std::runtime_error("Could not create the Calendar worker.");
            thread=CreateThread(nullptr,256*1024,run,this,0,nullptr);
            if(!thread)throw std::runtime_error("Could not start the Calendar worker.");
        }
        gateway->reset();
        KillTimer(owner,CalendarSyncService::timerId);busy=true;connecting=next.operation==Operation::Connect;
        EnterCriticalSection(&lock);job=std::move(next);LeaveCriticalSection(&lock);SetEvent(wake);
    }
    void schedule(bool debounce=false) {
        if(debounce){changedAt=GetTickCount();recentChange=true;}
        KillTimer(owner,CalendarSyncService::timerId);
        if(!owner||busy||!signedIn)return;
        auto next=repository.nextCalendarAttempt();if(!next)return;
        auto delay=std::max<std::int64_t>(50,std::min<std::int64_t>(86400000,(next-currentTime())*1000));
        if(recentChange) {
            DWORD elapsed=GetTickCount()-changedAt;
            if(elapsed<750)delay=std::max<std::int64_t>(delay,750-elapsed);
            else recentChange=false;
        }
        SetTimer(owner,CalendarSyncService::timerId,static_cast<UINT>(delay),nullptr);
    }
};
CalendarSyncService::CalendarSyncService(CalendarSyncRepository& r,std::unique_ptr<CalendarGateway> g):impl_(new Impl(r,std::move(g))){}
CalendarSyncService::~CalendarSyncService()=default;
void CalendarSyncService::attach(HWND owner) {
    impl_->owner=owner;auto c=impl_->repository.calendarConnection();auto config=impl_->repository.calendarConfig();
    try {impl_->signedIn=impl_->gateway->hasCredentials(config,c);}
    catch(const std::exception&) {impl_->signedIn=false;impl_->message=L"Google sign-in could not be read. Reconnect to continue; local tasks are available.";}
    impl_->schedule();
}
void CalendarSyncService::changed(){impl_->schedule(true);}
void CalendarSyncService::tick() {
    KillTimer(impl_->owner,timerId);if(impl_->busy||!impl_->signedIn)return;
    auto c=impl_->repository.calendarConnection();if(!c.enabled||c.blocked)return;
    impl_->repository.seedCalendar();
    CalendarWork work;
    if(impl_->repository.nextCalendarWork(currentTime(),work)) {
        Impl::Job job;job.operation=Impl::Operation::Sync;job.config=impl_->repository.calendarConfig();job.work=std::move(work);impl_->submit(std::move(job));
    } else impl_->schedule();
}
void CalendarSyncService::completed() {
    if(!impl_->busy)return;
    EnterCriticalSection(&impl_->lock);auto done=std::move(impl_->completion);LeaveCriticalSection(&impl_->lock);
    impl_->busy=false;impl_->connecting=false;
    if(done.job.operation==Impl::Operation::Connect) {
        if(done.error.empty()) {impl_->repository.connectCalendar(done.connection);impl_->signedIn=true;impl_->message=L"Connected. Enable publishing to send your scheduled tasks.";}
        else impl_->message=done.error;
    } else if(done.job.operation==Impl::Operation::Disconnect) {
        impl_->signedIn=false;impl_->disconnectPending=false;impl_->message=done.error.empty()?L"Disconnected. Published events remain in Google Calendar.":done.error;
    } else {
        impl_->repository.finishCalendarWork(done.job.work,done.result,currentTime());
        if(done.result.kind==CalendarResult::Kind::Reconnect)impl_->message=done.result.message;
    }
    if(impl_->cancelPending) {impl_->cancelPending=false;if(!done.connection.subject.empty())impl_->disconnectPending=true;}
    if(impl_->disconnectPending) {
        Impl::Job job;job.operation=Impl::Operation::Disconnect;job.config=impl_->repository.calendarConfig();job.connection=impl_->repository.calendarConnection();
        impl_->repository.enableCalendar(false);impl_->submit(std::move(job));return;
    }
    impl_->schedule();
}
void CalendarSyncService::connect() {
    Impl::Job job;job.operation=Impl::Operation::Connect;job.config=impl_->repository.calendarConfig();job.connection=impl_->repository.calendarConnection();
    if(job.config.clientId.empty())throw std::runtime_error("Choose Load client file before connecting.");
    impl_->message=L"Finish Google sign-in in your browser. You can cancel here.";impl_->cancelPending=false;impl_->submit(std::move(job));
}
void CalendarSyncService::setEnabled(bool enabled) {
    if(enabled&&!impl_->signedIn)throw std::runtime_error("Connect to Google on this Windows account first.");
    impl_->repository.enableCalendar(enabled);impl_->message=enabled?L"Publishing enabled. Existing eligible tasks are queued.":L"Publishing paused. Existing Calendar events remain.";
    impl_->schedule(true);
}
void CalendarSyncService::syncNow() {
    if(!impl_->signedIn)throw std::runtime_error("Connect to Google on this Windows account first.");
    auto c=impl_->repository.calendarConnection();if(c.blocked)throw std::runtime_error("Reconnect Google Calendar before retrying.");
    if(!c.enabled)throw std::runtime_error("Enable publishing before choosing Sync now.");
    impl_->repository.retryCalendar();impl_->message.clear();impl_->schedule();
}
void CalendarSyncService::disconnect() {
    impl_->repository.enableCalendar(false);impl_->message=L"Disconnecting; local tasks remain available.";
    if(impl_->busy){impl_->disconnectPending=true;impl_->gateway->cancel();return;}
    Impl::Job job;job.operation=Impl::Operation::Disconnect;job.config=impl_->repository.calendarConfig();job.connection=impl_->repository.calendarConnection();impl_->submit(std::move(job));
}
void CalendarSyncService::cancelConnect(){if(impl_->connecting){impl_->cancelPending=true;impl_->gateway->cancel();impl_->message=L"Cancelling Google sign-in...";}}
bool CalendarSyncService::busy()const{return impl_->busy;}
bool CalendarSyncService::connecting()const{return impl_->connecting;}
bool CalendarSyncService::signedIn()const{return impl_->signedIn;}
CalendarSyncRepository& CalendarSyncService::repository(){return impl_->repository;}
std::wstring CalendarSyncService::summary() {
    auto c=impl_->repository.calendarConnection();std::wstring text;
    if(!c.email.empty())text=c.email+L"\r\n";
    if(impl_->busy)text+=impl_->connecting?L"Waiting for browser sign-in...":impl_->disconnectPending?L"Disconnecting...":L"Synchronizing with Google...";
    else if(!impl_->signedIn)text+=L"Not connected on this Windows account.";
    else if(c.blocked)text+=L"Reconnect required. "+c.error;
    else text+=c.enabled?L"Publishing enabled. Pending tasks: "+number(impl_->repository.calendarPendingCount()):L"Connected. Publishing is paused.\r\nTasks with future reminders ready to publish: "+number(impl_->repository.calendarEligibleCount(currentTime()));
    if(c.enabled&&!c.blocked&&impl_->signedIn&&!impl_->busy) {
        auto next=impl_->repository.nextCalendarAttempt();
        if(next>currentTime()+1)text+=L"\r\nNext connection attempt: "+formattedTaskTime(next);
    }
    if(impl_->signedIn&&!impl_->busy) {
        auto attention=impl_->repository.calendarAttentionSummary();
        if(!attention.empty())text+=L"\r\n\r\n"+attention;
    }
    if(!impl_->message.empty())text+=L"\r\n\r\n"+impl_->message;
    return text;
}
}
