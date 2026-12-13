#include <winsock2.h>
#include <winerror.h>
#include "../infrastructure/google_calendar_gateway.h"
#include "../infrastructure/calendar_json.h"
#include <shellapi.h>
#include <map>

namespace dayapp {
namespace {
struct Socket {
    SOCKET value=INVALID_SOCKET;
    ~Socket(){if(value!=INVALID_SOCKET)closesocket(value);}
};
std::string decode(const std::string& value) {
    std::string out;
    auto hex=[](char c)->int {if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;if(c>='A'&&c<='F')return c-'A'+10;return -1;};
    for(std::size_t i=0;i<value.size();++i) {
        if(value[i]=='%') {if(i+2>=value.size())throw std::runtime_error("Invalid OAuth callback encoding.");int a=hex(value[i+1]),b=hex(value[i+2]);if(a<0||b<0)throw std::runtime_error("Invalid OAuth callback encoding.");out+=static_cast<char>(a*16+b);i+=2;}
        else out+=value[i]=='+'?' ':value[i];
    }
    return out;
}
}
bool parseGoogleCallback(const std::string& request,const std::string& expectedState,std::string& code,bool& denied) {
    code.clear();denied=false;
    if(request.size()>8192||expectedState.empty())return false;
    try {
        auto end=request.find(" HTTP/1.");
        if(request.compare(0,4,"GET ")!=0||end==std::string::npos||request.find("\r\n\r\n")==std::string::npos)return false;
        std::string path=request.substr(4,end-4);
        if(path.compare(0,16,"/oauth/callback?")!=0)return false;
        std::map<std::string,std::string> parameters;std::size_t pos=16;
        while(pos<=path.size()) {
            auto next=path.find('&',pos);std::string pair=path.substr(pos,next==std::string::npos?std::string::npos:next-pos);auto eq=pair.find('=');
            if(eq!=std::string::npos&&!parameters.emplace(decode(pair.substr(0,eq)),decode(pair.substr(eq+1))).second)return false;
            if(next==std::string::npos)break;
            pos=next+1;
        }
        if(parameters["state"]!=expectedState)return false;
        denied=parameters.count("error")!=0;code=parameters["code"];
        return denied||(!code.empty()&&code.size()<=4096&&code.find('\0')==std::string::npos);
    } catch(...) {code.clear();denied=false;return false;}
}
std::string googleAuthorizationCode(GoogleHttp& http,const std::wstring& clientId,const std::string& challenge,const std::string& state,std::string& redirectUri) {
    struct Winsock {bool ready=false;~Winsock(){if(ready)WSACleanup();}} runtime;
    WSADATA ws{};if(WSAStartup(MAKEWORD(2,2),&ws))throw std::runtime_error("Could not start the sign-in callback.");runtime.ready=true;
    Socket listener;listener.value=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if(listener.value==INVALID_SOCKET)throw std::runtime_error("Could not create the sign-in callback.");
    BOOL exclusive=TRUE;setsockopt(listener.value,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,reinterpret_cast<const char*>(&exclusive),sizeof(exclusive));
    sockaddr_in address{};address.sin_family=AF_INET;address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);address.sin_port=0;
    if(bind(listener.value,reinterpret_cast<sockaddr*>(&address),sizeof(address))==SOCKET_ERROR||listen(listener.value,4)==SOCKET_ERROR)throw std::runtime_error("Could not listen on the local sign-in callback.");
    int size=sizeof(address);if(getsockname(listener.value,reinterpret_cast<sockaddr*>(&address),&size))throw std::runtime_error("Could not read the sign-in callback address.");
    redirectUri="http://127.0.0.1:"+std::to_string(ntohs(address.sin_port))+"/oauth/callback";
    const std::string scopes="openid email https://www.googleapis.com/auth/calendar.app.created https://www.googleapis.com/auth/calendar.calendarlist.readonly";
    std::string url="https://accounts.google.com/o/oauth2/v2/auth?client_id="+urlEncode(toUtf8(clientId))+"&redirect_uri="+urlEncode(redirectUri)+"&response_type=code&scope="+urlEncode(scopes)+"&code_challenge_method=S256&code_challenge="+urlEncode(challenge)+"&state="+urlEncode(state)+"&access_type=offline&prompt=consent";
    if(reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",fromUtf8(url).c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)throw std::runtime_error("Could not open your browser for Google sign-in.");
    DWORD start=GetTickCount();
    while(static_cast<DWORD>(GetTickCount()-start)<180000) {
        if(http.cancelled())throw std::runtime_error("Google sign-in cancelled.");
        fd_set reads;FD_ZERO(&reads);FD_SET(listener.value,&reads);timeval timeout{0,250000};
        int ready=select(0,&reads,nullptr,nullptr,&timeout);if(ready==SOCKET_ERROR)throw std::runtime_error("Google sign-in callback failed.");if(!ready)continue;
        Socket client;client.value=accept(listener.value,nullptr,nullptr);if(client.value==INVALID_SOCKET)continue;
        DWORD deadline=500;setsockopt(client.value,SOL_SOCKET,SO_RCVTIMEO,reinterpret_cast<const char*>(&deadline),sizeof(deadline));
        std::string request;char buffer[2048];DWORD receivedAt=GetTickCount();
        while(request.size()<8192&&request.find("\r\n\r\n")==std::string::npos&&static_cast<DWORD>(GetTickCount()-receivedAt)<2000&&!http.cancelled()) {
            int remaining=static_cast<int>(8192-request.size());
            int n=recv(client.value,buffer,std::min<int>(sizeof(buffer),remaining),0);if(n<=0)break;request.append(buffer,n);
        }
        bool denied=false;std::string code;bool valid=parseGoogleCallback(request,state,code,denied);
        const char* response=valid?"HTTP/1.1 200 OK\r\nContent-Type: text/plain; charset=utf-8\r\nCache-Control: no-store\r\nConnection: close\r\n\r\nYou can close this tab and return to Perch.":"HTTP/1.1 400 Bad Request\r\nConnection: close\r\n\r\nInvalid sign-in callback.";
        send(client.value,response,static_cast<int>(std::strlen(response)),0);
        if(valid){if(denied)throw std::runtime_error("Google sign-in was declined. Your tasks remain on this device.");return code;}
    }
    throw std::runtime_error("Google sign-in timed out. Choose Connect to try again.");
}
}
