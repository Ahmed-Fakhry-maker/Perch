#include "google_http.h"
#include <algorithm>
#include <cwchar>

namespace dayapp {
// Small WinHTTP ABI boundary: the repository's legacy MinGW SDK has no winhttp.h.
// Resolve only documented Windows APIs, from the absolute system DLL path.
struct GoogleHttp::Impl {
    HMODULE library=nullptr;
    HANDLE session=nullptr;
    std::map<std::wstring,HANDLE> connections;
    std::atomic<bool> cancelled{false};
    HANDLE (WINAPI *open)(LPCWSTR,DWORD,LPCWSTR,LPCWSTR,DWORD)=nullptr;
    HANDLE (WINAPI *connect)(HANDLE,LPCWSTR,WORD,DWORD)=nullptr;
    HANDLE (WINAPI *openRequest)(HANDLE,LPCWSTR,LPCWSTR,LPCWSTR,LPCWSTR,LPCWSTR*,DWORD)=nullptr;
    BOOL (WINAPI *send)(HANDLE,LPCWSTR,DWORD,LPVOID,DWORD,DWORD,DWORD_PTR)=nullptr;
    BOOL (WINAPI *receive)(HANDLE,LPVOID)=nullptr;
    BOOL (WINAPI *headers)(HANDLE,DWORD,LPCWSTR,LPVOID,LPDWORD,LPDWORD)=nullptr;
    BOOL (WINAPI *read)(HANDLE,LPVOID,DWORD,LPDWORD)=nullptr;
    BOOL (WINAPI *close)(HANDLE)=nullptr;
    BOOL (WINAPI *setOption)(HANDLE,DWORD,LPVOID,DWORD)=nullptr;
    BOOL (WINAPI *timeouts)(HANDLE,int,int,int,int)=nullptr;
    template<class T> void load(T& target,const char* name) {
        target=reinterpret_cast<T>(GetProcAddress(library,name));
        if(!target)throw std::runtime_error("Windows WinHTTP is unavailable. Update Windows.");
    }
    ~Impl() {for(auto& c:connections)if(close)close(c.second);if(session&&close)close(session);if(library)FreeLibrary(library);}
    void initialize() {
        if(session)return;
        if(!library) {
            wchar_t system[MAX_PATH]{};if(!GetSystemDirectoryW(system,MAX_PATH))throw std::runtime_error("Cannot locate Windows networking.");
            library=LoadLibraryW((std::wstring(system)+L"\\winhttp.dll").c_str());
            if(!library)throw std::runtime_error("Windows WinHTTP is unavailable.");
            load(open,"WinHttpOpen");load(connect,"WinHttpConnect");load(openRequest,"WinHttpOpenRequest");load(send,"WinHttpSendRequest");
            load(receive,"WinHttpReceiveResponse");load(headers,"WinHttpQueryHeaders");load(read,"WinHttpReadData");
            load(close,"WinHttpCloseHandle");load(setOption,"WinHttpSetOption");load(timeouts,"WinHttpSetTimeouts");
        }
        session=open(L"Perch/1.1",4,nullptr,nullptr,0); // automatic system proxy; Windows 10 baseline
        if(!session)throw std::runtime_error("Could not initialize Windows networking.");
        timeouts(session,5000,5000,5000,5000);
        DWORD tls12=0x800;setOption(session,84,&tls12,sizeof(tls12));
    }
    void check() {if(cancelled.load())throw std::runtime_error("Calendar operation cancelled.");}
};
GoogleHttp::GoogleHttp():impl_(new Impl){}
GoogleHttp::~GoogleHttp()=default;
void GoogleHttp::cancel(){impl_->cancelled.store(true);}
void GoogleHttp::reset(){impl_->cancelled.store(false);}
bool GoogleHttp::cancelled()const{return impl_->cancelled.load();}
GoogleHttpResponse GoogleHttp::request(const std::wstring& host,const std::wstring& path,const wchar_t* method,
    const std::string& body,const std::string& token,const std::wstring& etag,bool form) {
    if(host!=L"www.googleapis.com"&&host!=L"oauth2.googleapis.com"&&host!=L"openidconnect.googleapis.com")
        throw std::invalid_argument("Unrecognized Google API host.");
    if(path.empty()||path[0]!=L'/'||body.size()>1024*1024||token.find_first_of("\r\n")!=std::string::npos||etag.find_first_of(L"\r\n")!=std::wstring::npos)
        throw std::invalid_argument("Invalid Google API request.");
    impl_->check();impl_->initialize();
    HANDLE connection=nullptr;auto existing=impl_->connections.find(host);
    if(existing!=impl_->connections.end())connection=existing->second;
    else {connection=impl_->connect(impl_->session,host.c_str(),443,0);if(connection)impl_->connections.emplace(host,connection);}
    if(!connection)throw std::runtime_error("Could not connect to Google. Check your internet connection.");
    struct Request {Impl* api;HANDLE handle;~Request(){if(handle)api->close(handle);}};
    Request r{impl_.get(),impl_->openRequest(connection,method,path.c_str(),nullptr,nullptr,nullptr,0x00800000)};
    if(!r.handle)throw std::runtime_error("Could not prepare the Google request.");
    DWORD noRedirect=0;
    if(!impl_->setOption(r.handle,88,&noRedirect,sizeof(noRedirect)))throw std::runtime_error("Could not protect the Google request from redirects.");
    std::wstring h=L"Content-Type: "+std::wstring(form?L"application/x-www-form-urlencoded":L"application/json; charset=utf-8")+L"\r\n";
    if(!token.empty())h+=L"Authorization: Bearer "+fromUtf8(token)+L"\r\n";
    if(!etag.empty())h+=L"If-Match: "+etag+L"\r\n";
    DWORD started=GetTickCount();
    if(!impl_->send(r.handle,h.c_str(),static_cast<DWORD>(h.size()),body.empty()?nullptr:const_cast<char*>(body.data()),static_cast<DWORD>(body.size()),static_cast<DWORD>(body.size()),0)||!impl_->receive(r.handle,nullptr))
        throw std::runtime_error("Google could not be reached. Perch will retry.");
    impl_->check();GoogleHttpResponse result;DWORD size=sizeof(DWORD),status=0;
    if(!impl_->headers(r.handle,19|0x20000000,nullptr,&status,&size,nullptr))throw std::runtime_error("Invalid HTTP response from Google.");
    result.status=status;
    wchar_t header[512]{};size=sizeof(header);
    if(impl_->headers(r.handle,65535,L"Date",header,&size,nullptr)) {
        auto parse=reinterpret_cast<BOOL(WINAPI*)(LPCWSTR,SYSTEMTIME*)>(GetProcAddress(impl_->library,"WinHttpTimeToSystemTime"));
        SYSTEMTIME utc{};FILETIME value{};
        if(parse&&parse(header,&utc)&&SystemTimeToFileTime(&utc,&value)) {
            ULARGE_INTEGER ticks{};ticks.LowPart=value.dwLowDateTime;ticks.HighPart=value.dwHighDateTime;
            result.serverTimeMilliseconds=static_cast<std::int64_t>(ticks.QuadPart/10000)-11644473600000LL;
        }
    }
    size=sizeof(header);
    if(impl_->headers(r.handle,65535,L"ETag",header,&size,nullptr))result.etag=header;
    size=sizeof(header);
    if(impl_->headers(r.handle,65535,L"Retry-After",header,&size,nullptr)) {
        wchar_t* end=nullptr;long seconds=std::wcstol(header,&end,10);
        if(end && !*end && seconds>0)result.retryAfter=static_cast<int>(std::min<long>(86400,seconds));
        else { // Retry-After may also be an RFC 7231 HTTP date.
            SYSTEMTIME t{};auto toTime=reinterpret_cast<BOOL(WINAPI*)(LPCWSTR,SYSTEMTIME*)>(GetProcAddress(impl_->library,"WinHttpTimeToSystemTime"));
            FILETIME ft{};if(toTime&&toTime(header,&t)&&SystemTimeToFileTime(&t,&ft)) {
                ULARGE_INTEGER ticks{};ticks.LowPart=ft.dwLowDateTime;ticks.HighPart=ft.dwHighDateTime;
                FILETIME current{};GetSystemTimeAsFileTime(&current);ULARGE_INTEGER now{};now.LowPart=current.dwLowDateTime;now.HighPart=current.dwHighDateTime;
                if(ticks.QuadPart>now.QuadPart)result.retryAfter=static_cast<int>(std::min<ULONGLONG>(86400,(ticks.QuadPart-now.QuadPart)/10000000+1));
            }
        }
    }
    char buffer[8192];
    for(;;) {
        impl_->check();if(static_cast<DWORD>(GetTickCount()-started)>20000)throw std::runtime_error("Google request timed out. Perch will retry.");
        DWORD received=0;if(!impl_->read(r.handle,buffer,sizeof(buffer),&received))throw std::runtime_error("Google response was interrupted. Perch will retry.");
        if(!received)break;
        if(result.body.size()+received>1024*1024)throw std::runtime_error("Google response exceeded the size limit.");
        result.body.append(buffer,received);
    }
    return result;
}
}
