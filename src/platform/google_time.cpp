#include <winsock2.h>
#include <winerror.h>
#include <ws2tcpip.h>
#include <wincrypt.h>
#include <shellapi.h>
#include <objbase.h>
#include "google_time.h"
#include "google_http.h"
#include "../domain/ntp_time.h"
#include <atomic>

namespace dayapp {
namespace {
std::uint64_t ticks() {
    using Function=ULONGLONG (WINAPI*)();
    static auto function=reinterpret_cast<Function>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"GetTickCount64"));
    if(!function)throw std::runtime_error("Google time requires Windows 10 or later.");
    return function();
}
std::int64_t systemMilliseconds() {
    FILETIME value{};GetSystemTimeAsFileTime(&value);ULARGE_INTEGER time{};time.LowPart=value.dwLowDateTime;time.HighPart=value.dwHighDateTime;
    return static_cast<std::int64_t>(time.QuadPart/10000)-11644473600000LL;
}
struct Socket {SOCKET value=INVALID_SOCKET;~Socket(){if(value!=INVALID_SOCKET)closesocket(value);}};
struct Winsock {bool started=false;~Winsock(){if(started)WSACleanup();}};
struct Addresses {addrinfo* value=nullptr;~Addresses(){if(value)freeaddrinfo(value);}};
struct Crypto {HCRYPTPROV value=0;~Crypto(){if(value)CryptReleaseContext(value,0);}};
DWORD setWindowsUtc(std::int64_t milliseconds) {
    ULARGE_INTEGER ticks{};ticks.QuadPart=static_cast<ULONGLONG>(milliseconds+11644473600000LL)*10000ULL;
    FILETIME file{ticks.LowPart,ticks.HighPart};SYSTEMTIME utc{};
    if(!FileTimeToSystemTime(&file,&utc))return GetLastError();
    // SetSystemTime uses UTC, sets both date and time, and manages
    // SE_SYSTEMTIME_NAME itself. Ordinary accounts may lack this privilege.
    if(!SetSystemTime(&utc))return GetLastError();
    return ERROR_SUCCESS;
}
DWORD requestClockElevation() {
    wchar_t executable[32768]{};
    DWORD length=GetModuleFileNameW(nullptr,executable,32768);
    if(!length||length>=32768)return ERROR_BAD_PATHNAME;
    // Run only the clock operation. Never pass a caller-supplied timestamp or data folder.
    SHELLEXECUTEINFOW launch{};
    launch.cbSize=sizeof(launch);
    launch.fMask=SEE_MASK_NOCLOSEPROCESS|SEE_MASK_FLAG_DDEWAIT|SEE_MASK_FLAG_NO_UI;
    launch.lpVerb=L"runas";
    launch.lpFile=executable;
    launch.lpParameters=clockHelperSwitch;
    launch.nShow=SW_HIDE;
    HRESULT initialized=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    DWORD result=ERROR_GEN_FAILURE;
    if(!ShellExecuteExW(&launch))result=GetLastError();
    else if(launch.hProcess) {
        DWORD wait=WaitForSingleObject(launch.hProcess,45000);
        if(wait==WAIT_OBJECT_0) {
            if(!GetExitCodeProcess(launch.hProcess,&result))result=GetLastError();
        }else result=wait==WAIT_TIMEOUT?ERROR_TIMEOUT:GetLastError();
        CloseHandle(launch.hProcess);
    }
    if(SUCCEEDED(initialized))CoUninitialize();
    return result;
}
bool needsPermission(DWORD error) {
    return error==ERROR_PRIVILEGE_NOT_HELD||error==ERROR_ACCESS_DENIED||error==ERROR_NOT_ALL_ASSIGNED;
}
}
ComputerClockResult correctComputerClock(const GoogleClockReading& reading,std::int64_t computerMilliseconds,
    const std::function<DWORD(std::int64_t)>& setUtc,const std::function<DWORD()>& requestElevation) {
    ComputerClockResult result;
    // Never set Windows from computer fallback, retained offline time, or an old sample.
    if(!reading.synchronized||reading.syncing||!reading.error.empty()||reading.sampleAgeMilliseconds>10000||
        reading.utcMilliseconds<946684800000LL||reading.utcMilliseconds>4102444800000LL)return result;
    const std::int64_t tolerance=reading.httpsFallback?5000:2000;
    auto difference=computerMilliseconds-reading.utcMilliseconds;
    if(!reading.forceWindows&&difference>-tolerance&&difference<tolerance){result.status=ComputerClockStatus::Matched;return result;}
    result.error=setUtc(reading.utcMilliseconds);
    if(reading.forceWindows&&needsPermission(result.error)&&requestElevation)
        result.error=requestElevation();
    result.status=result.error==ERROR_SUCCESS?ComputerClockStatus::Corrected:
        result.error==ERROR_CANCELLED?ComputerClockStatus::Cancelled:
        needsPermission(result.error)?ComputerClockStatus::PermissionRequired:ComputerClockStatus::Failed;
    return result;
}
DWORD runClockHelper() {
    // Approval may take a while. Fetch a fresh sample after it, with no recursive elevation.
    GoogleClock source;
    source.sync();
    const auto start=ticks();
    while(ticks()-start<30000) {
        auto reading=source.read();
        if(!reading.syncing) {
            reading.forceWindows=true;
            auto result=correctComputerClock(reading,systemMilliseconds(),setWindowsUtc);
            return result.status==ComputerClockStatus::NotChecked?ERROR_INVALID_TIME:result.error;
        }
        Sleep(25);
    }
    return ERROR_TIMEOUT;
}
struct GoogleClock::State {
    CRITICAL_SECTION lock;
    std::atomic<bool> cancel{false};
    NetworkTimeAnchor anchor;
    bool busy=false,attempted=false,httpsFallback=false;
    std::uint64_t nextAttempt=0;
    std::wstring error;
    bool correctWindowsTime=false,forceWindows=false;
    ComputerClockResult computerClock;
    explicit State(bool correct):correctWindowsTime(correct){InitializeCriticalSection(&lock);}
    ~State(){DeleteCriticalSection(&lock);}
    static DWORD WINAPI run(void* argument) {
        std::unique_ptr<std::shared_ptr<State>> holder(static_cast<std::shared_ptr<State>*>(argument));auto self=*holder;
        std::int64_t sample=0;std::uint64_t receivedAt=0;std::wstring error;bool httpsFallback=false;
        try {
            Winsock winsock;WSADATA data{};
            if(WSAStartup(MAKEWORD(2,2),&data))throw std::runtime_error("Windows networking is unavailable.");
            winsock.started=true;
            Addresses addresses;addrinfo hints{};hints.ai_socktype=SOCK_DGRAM;hints.ai_protocol=IPPROTO_UDP;hints.ai_family=AF_UNSPEC;
            if(getaddrinfo("time.google.com","123",&hints,&addresses.value))throw std::runtime_error("Cannot reach time.google.com. Check your Internet connection.");
            Crypto crypto;
            if(!CryptAcquireContextW(&crypto.value,nullptr,nullptr,PROV_RSA_FULL,CRYPT_VERIFYCONTEXT))throw std::runtime_error("Could not prepare a Google time request.");
            int attempts=0;
            for(auto address=addresses.value;address&&attempts<3&&!self->cancel.load();address=address->ai_next,++attempts) {
                Socket socket;socket.value=::socket(address->ai_family,address->ai_socktype,address->ai_protocol);
                if(socket.value==INVALID_SOCKET||connect(socket.value,address->ai_addr,static_cast<int>(address->ai_addrlen)))continue;
                NtpPacket request{};request[0]=0x23; // SNTP v4 client; response must echo this nonce.
                if(!CryptGenRandom(crypto.value,8,request.data()+40))throw std::runtime_error("Could not prepare a Google time request.");
                auto started=ticks();
                if(send(socket.value,reinterpret_cast<const char*>(request.data()),request.size(),0)!=static_cast<int>(request.size()))continue;
                while(!self->cancel.load()&&ticks()-started<1500) {
                    fd_set readable;FD_ZERO(&readable);FD_SET(socket.value,&readable);timeval timeout{0,100000};
                    int ready=select(0,&readable,nullptr,nullptr,&timeout);if(ready<0)break;if(!ready)continue;
                    unsigned char response[512]{};int length=recv(socket.value,reinterpret_cast<char*>(response),sizeof(response),0);receivedAt=ticks();
                    if(length<48)break;
                    NtpPacket packet{};std::copy(response,response+48,packet.begin());
                    try {sample=ntpSample(request,packet,receivedAt-started);}catch(const std::exception&){break;}
                    break;
                }
                if(sample)break;
            }
            if(!sample&&!self->cancel.load())throw std::runtime_error("Google NTP did not respond. Your network may block UDP port 123.");
        }catch(const std::exception& exception){error=fromUtf8(exception.what());}
        auto secureSample=[](std::uint64_t& received) {
            GoogleHttp http;auto started=ticks();
            auto response=http.request(L"www.googleapis.com",L"/?perch_time="+number(started),L"HEAD");received=ticks();
            if((response.status!=200&&response.status!=204&&response.status!=404)||response.serverTimeMilliseconds<946684800000LL||
                response.serverTimeMilliseconds>4102444800000LL||received-started>4000)
                throw std::runtime_error("Google HTTPS time was unavailable or delayed.");
            // HTTP Date has one-second resolution. Account for quantization
            // and approximate return-path latency; identify this fallback in UI.
            return response.serverTimeMilliseconds+500+static_cast<std::int64_t>(received-started)/2;
        };
        if(sample&&!self->cancel.load()&&needsSecureConfirmation(sample+static_cast<std::int64_t>(ticks()-receivedAt),systemMilliseconds())) {
            // NTP is not authenticated. Do not trust it alone for a large jump.
            try {
                std::uint64_t received=0;auto secure=secureSample(received);
                auto expected=sample+static_cast<std::int64_t>(received-receivedAt);
                if(!timesAgree(expected,secure))throw std::runtime_error("Google time sources disagree. Windows time was left unchanged.");
            }catch(const std::exception& exception){sample=0;error=fromUtf8(exception.what());}
        }
        else if(!sample&&!self->cancel.load()) {
            try {sample=secureSample(receivedAt);httpsFallback=true;error.clear();}
            catch(const std::exception& exception){error=fromUtf8(exception.what());}
        }
        ComputerClockResult computerClock;
        if(sample&&self->correctWindowsTime&&!self->cancel.load()) {
            GoogleClockReading reading;reading.synchronized=true;reading.httpsFallback=httpsFallback;
            auto now=ticks();reading.sampleAgeMilliseconds=now-receivedAt;
            reading.utcMilliseconds=sample+static_cast<std::int64_t>(reading.sampleAgeMilliseconds);
            reading.forceWindows=self->forceWindows;
            computerClock=correctComputerClock(reading,systemMilliseconds(),setWindowsUtc,requestClockElevation);
            if(reading.forceWindows&&computerClock.status==ComputerClockStatus::Corrected) {
                const auto expected=sample+static_cast<std::int64_t>(ticks()-receivedAt);
                const auto difference=systemMilliseconds()-expected;
                if(difference>2000||difference< -2000)
                    computerClock={ComputerClockStatus::Failed,ERROR_TIME_SKEW};
            }
        }
        EnterCriticalSection(&self->lock);
        if(sample){self->anchor.set(sample,receivedAt);self->httpsFallback=httpsFallback;self->error.clear();}else self->error=error;
        self->busy=false;self->nextAttempt=ticks()+(sample?300000:60000);
        self->computerClock=computerClock;
        LeaveCriticalSection(&self->lock);
        return 0;
    }
};
GoogleClock::GoogleClock(bool correctWindowsTime):state_(std::make_shared<State>(correctWindowsTime)){}
GoogleClock::~GoogleClock(){state_->cancel.store(true);}
void GoogleClock::sync(ClockSync mode) {
    auto now=ticks();EnterCriticalSection(&state_->lock);
    if(state_->busy||(mode==ClockSync::Scheduled&&state_->attempted&&now<state_->nextAttempt)){LeaveCriticalSection(&state_->lock);return;}
    state_->forceWindows=mode==ClockSync::ForceWindows&&state_->correctWindowsTime;
    state_->computerClock={};
    state_->busy=true;state_->attempted=true;LeaveCriticalSection(&state_->lock);
    auto argument=new std::shared_ptr<State>(state_);HANDLE thread=CreateThread(nullptr,0,State::run,argument,0,nullptr);
    if(thread)CloseHandle(thread);
    else {delete argument;EnterCriticalSection(&state_->lock);state_->busy=false;state_->nextAttempt=now+60000;state_->error=L"Could not start Google time synchronization.";LeaveCriticalSection(&state_->lock);}
}
GoogleClockReading GoogleClock::read()const {
    auto now=ticks();GoogleClockReading value;EnterCriticalSection(&state_->lock);
    value.synchronized=state_->anchor.available();value.syncing=state_->busy;value.error=state_->error;value.httpsFallback=state_->httpsFallback;
    value.utcMilliseconds=value.synchronized?state_->anchor.now(now):systemMilliseconds();
    value.sampleAgeMilliseconds=value.synchronized?state_->anchor.age(now):0;
    value.forceWindows=state_->forceWindows;
    value.computerClock=state_->computerClock;LeaveCriticalSection(&state_->lock);
    return value;
}
}
