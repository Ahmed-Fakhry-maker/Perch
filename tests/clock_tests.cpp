#include "../src/domain/ntp_time.h"
#include "../src/platform/google_time.h"
#include "../src/platform/task_time.h"
#include <iostream>
#include <functional>
#include <cstring>
using namespace dayapp;
int checks=0;
void expect(bool condition,const char* message){++checks;if(!condition)throw std::runtime_error(message);}
void rejects(const std::function<void()>& action,const char* message){bool rejected=false;try{action();}catch(const std::exception&){rejected=true;}expect(rejected,message);}
void stamp(NtpPacket& packet,int offset,std::int64_t utc) {
    std::uint64_t seconds=static_cast<std::uint64_t>(utc/1000+2208988800LL),fraction=(static_cast<std::uint64_t>(utc%1000)<<32)/1000;
    for(int i=3;i>=0;--i){packet[offset+i]=static_cast<unsigned char>(seconds);seconds>>=8;packet[offset+4+i]=static_cast<unsigned char>(fraction);fraction>>=8;}
}
int main(int argc,char** argv){try {
    if(argc>1&&!std::strcmp(argv[1],"--live")) {
        GoogleClock clock;clock.sync(ClockSync::Refresh);
        for(int i=0;i<600;++i){auto reading=clock.read();if(reading.synchronized){std::wcout<<L"Google UTC seconds: "<<reading.utcMilliseconds/1000<<L"; local: "<<formattedTaskTime(reading.utcMilliseconds/1000)<<L"; "<<utcOffsetText(utcOffsetMinutes(localTaskTime(reading.utcMilliseconds/1000),reading.utcMilliseconds/1000))<<(reading.httpsFallback?L"; source=Google HTTPS":L"; source=Google NTP")<<L'\n';return 0;}if(!reading.syncing){std::wcerr<<reading.error<<L'\n';return 1;}Sleep(50);}
        std::cerr<<"Google time synchronization timed out.\n";return 1;
    }
    NtpPacket request{},response{};request[0]=0x23;for(int i=40;i<48;++i)request[i]=static_cast<unsigned char>(i);
    response[0]=0x24;response[1]=1;std::copy(request.begin()+40,request.end(),response.begin()+24);
    std::int64_t base=1796925600000LL;stamp(response,32,base);stamp(response,40,base+10);
    auto sample=ntpSample(request,response,100);expect(sample>=base+53&&sample<=base+55,"Google sample compensates return-path network latency");
    auto invalid=response;invalid[24]^=1;rejects([&]{ntpSample(request,invalid,100);},"Unrelated reply rejected");
    invalid=response;invalid[0]=0xE4;rejects([&]{ntpSample(request,invalid,100);},"Unsynchronized server rejected");
    invalid=response;invalid[1]=0;rejects([&]{ntpSample(request,invalid,100);},"Rate-limited server rejected");
    invalid=response;invalid[0]=0x23;rejects([&]{ntpSample(request,invalid,100);},"Client-mode response rejected");
    invalid=response;invalid[1]=16;rejects([&]{ntpSample(request,invalid,100);},"Invalid stratum rejected");
    invalid=response;stamp(invalid,40,base-100);rejects([&]{ntpSample(request,invalid,100);},"Reversed server timestamps rejected");
    rejects([&]{ntpSample(request,response,5000);},"Slow samples rejected");
    invalid=response;stamp(invalid,40,base+1000);rejects([&]{ntpSample(request,invalid,100);},"Impossible processing delay rejected");
    invalid=response;std::fill(invalid.begin()+40,invalid.end(),0);rejects([&]{ntpSample(request,invalid,100);},"Empty timestamp rejected");
    stamp(response,32,2208988800000LL);stamp(response,40,2208988800000LL);expect(ntpSample(request,response,0)==2208988800000LL,"NTP era rollover after 2036");
    NetworkTimeAnchor clock;expect(!clock.available(),"No sample before synchronization");clock.set(base,1000);expect(clock.now(2500)==base+1500,"Synchronized time advances independently of system wall-clock changes");expect(clock.now(3601000)==base+3600000,"Synchronized time includes elapsed sleep");expect(clock.age(2500)==1500,"Last sync age uses elapsed time");
    GoogleClockReading reading;reading.utcMilliseconds=base;
    int writes=0;std::int64_t written=0;DWORD setterError=ERROR_SUCCESS;
    auto setter=[&](std::int64_t utc){++writes;written=utc;return setterError;};
    auto correction=[&](std::int64_t computer){return correctComputerClock(reading,computer,setter);};
    expect(correction(base+86400000).status==ComputerClockStatus::NotChecked&&writes==0,"Computer fallback never sets Windows time");
    reading.synchronized=true;reading.syncing=true;
    expect(correction(base+86400000).status==ComputerClockStatus::NotChecked&&writes==0,"An in-progress sync never sets Windows time");
    reading.syncing=false;reading.error=L"Offline";
    expect(correction(base+86400000).status==ComputerClockStatus::NotChecked&&writes==0,"Retained offline sample never sets Windows time");
    reading.error.clear();reading.sampleAgeMilliseconds=10001;
    expect(correction(base+86400000).status==ComputerClockStatus::NotChecked&&writes==0,"Stale sample never sets Windows time");
    reading.sampleAgeMilliseconds=0;reading.utcMilliseconds=0;
    expect(correction(base).status==ComputerClockStatus::NotChecked&&writes==0,"Invalid zero target never sets Windows time");
    reading.utcMilliseconds=4102444800001LL;
    expect(correction(base).status==ComputerClockStatus::NotChecked&&writes==0,"Out-of-range target never sets Windows time");
    reading.utcMilliseconds=base;
    expect(correction(base).status==ComputerClockStatus::Matched&&writes==0,"Matching time needs no permission or write");
    expect(correction(base+1999).status==ComputerClockStatus::Matched&&writes==0,"Small positive NTP drift is ignored");
    expect(correction(base-1999).status==ComputerClockStatus::Matched&&writes==0,"Small negative NTP drift is ignored");
    expect(correction(base+2000).status==ComputerClockStatus::Corrected&&writes==1&&written==base,"NTP threshold corrects an ahead clock using UTC");
    expect(correction(base-2000).status==ComputerClockStatus::Corrected&&writes==2&&written==base,"NTP threshold corrects a behind clock using UTC");
    expect(correction(base+86400000).status==ComputerClockStatus::Corrected&&written==base,"Wrong date ahead is corrected");
    expect(correction(base-366LL*86400000).status==ComputerClockStatus::Corrected&&written==base,"Wrong date and year behind are corrected");
    reading.httpsFallback=true;writes=0;
    expect(correction(base+4999).status==ComputerClockStatus::Matched&&writes==0,"HTTPS lower precision uses a wider tolerance");
    expect(correction(base-4999).status==ComputerClockStatus::Matched&&writes==0,"HTTPS negative drift within tolerance is ignored");
    expect(correction(base+5000).status==ComputerClockStatus::Corrected&&writes==1,"HTTPS threshold corrects an ahead clock");
    expect(correction(base-5000).status==ComputerClockStatus::Corrected&&writes==2,"HTTPS threshold corrects a behind clock");
    for(DWORD error:{DWORD(ERROR_PRIVILEGE_NOT_HELD),DWORD(ERROR_ACCESS_DENIED),DWORD(ERROR_NOT_ALL_ASSIGNED)}) {
        setterError=error;auto result=correction(base+86400000);
        expect(result.status==ComputerClockStatus::PermissionRequired&&result.error==error,"Windows permission failure is reported without claiming success");
    }
    setterError=ERROR_INVALID_PARAMETER;auto result=correction(base+86400000);
    expect(result.status==ComputerClockStatus::Failed&&result.error==setterError,"Unexpected Windows failure retains its error code");
    int prompts=0;DWORD approval=ERROR_SUCCESS;
    auto elevate=[&]{++prompts;return approval;};
    auto manual=[&]{return correctComputerClock(reading,base,setter,elevate);};
    setterError=ERROR_ACCESS_DENIED;
    expect(correctComputerClock(reading,base+86400000,setter,elevate).status==ComputerClockStatus::PermissionRequired&&prompts==0,
        "Background correction never requests elevation");
    reading.forceWindows=true;writes=0;setterError=ERROR_SUCCESS;
    reading.utcMilliseconds=base+50;
    expect(manual().status==ComputerClockStatus::Corrected&&writes==1&&written==base+50&&prompts==0,
        "Force applies the HTTPS sample even at 50ms drift");
    reading.httpsFallback=false;reading.utcMilliseconds=base;
    expect(manual().status==ComputerClockStatus::Corrected&&writes==2&&written==base,
        "Force writes fresh NTP time even when the clocks match");
    setterError=ERROR_PRIVILEGE_NOT_HELD;
    expect(manual().status==ComputerClockStatus::Corrected&&prompts==1,"Manual correction can request one-time elevation");
    approval=ERROR_CANCELLED;
    expect(manual().status==ComputerClockStatus::Cancelled&&prompts==2,"Declining elevation cancels without retry");
    approval=ERROR_INVALID_TIME;
    expect(manual().status==ComputerClockStatus::Failed&&prompts==3,"Helper failure is not reported as a correction");
    setterError=ERROR_INVALID_PARAMETER;
    expect(manual().status==ComputerClockStatus::Failed&&prompts==3,"Unrelated errors never prompt");
    writes=0;setterError=ERROR_ACCESS_DENIED;reading.sampleAgeMilliseconds=10001;
    expect(manual().status==ComputerClockStatus::NotChecked&&writes==0&&prompts==3,"Force rejects stale samples");
    reading.sampleAgeMilliseconds=0;reading.error=L"Offline";
    expect(manual().status==ComputerClockStatus::NotChecked&&writes==0&&prompts==3,"Force rejects retained samples after failure");
    reading.error.clear();reading.synchronized=false;
    expect(manual().status==ComputerClockStatus::NotChecked&&writes==0&&prompts==3,"Force never copies computer fallback time");
    expect(utcOffsetText(120)==L"UTC+02:00"&&utcOffsetText(180)==L"UTC+03:00"&&utcOffsetText(-210)==L"UTC-03:30","Explicit time-zone display");
    SYSTEMTIME local{};local.wYear=2026;local.wMonth=12;local.wDay=11;local.wHour=1;
    SYSTEMTIME utc=local;utc.wDay=10;utc.wHour=23;FILETIME file{};SystemTimeToFileTime(&utc,&file);ULARGE_INTEGER ticks{};ticks.LowPart=file.dwLowDateTime;ticks.HighPart=file.dwHighDateTime;
    auto seconds=static_cast<std::int64_t>(ticks.QuadPart/10000000ULL)-11644473600LL;expect(utcOffsetMinutes(local,seconds)==120,"UTC offset handles local date rollover");
    std::cout<<"PASS: "<<checks<<" Google and Windows clock checks (fake packets and clock setter; no network or system clock changes).\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
