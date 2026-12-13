#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
#include <stdexcept>

namespace dayapp {
using NtpPacket=std::array<unsigned char,48>;
inline std::int64_t ntpTimestamp(const unsigned char* bytes) {
    std::uint64_t seconds=0,fraction=0;
    for(int i=0;i<4;++i){seconds=(seconds<<8)|bytes[i];fraction=(fraction<<8)|bytes[i+4];}
    if(!seconds&&!fraction)throw std::runtime_error("Google returned an empty time stamp.");
    if(seconds<2208988800ULL)seconds+=4294967296ULL; // NTP era rollover in 2036.
    auto ms=static_cast<std::int64_t>((seconds-2208988800ULL)*1000+(fraction*1000>>32));
    if(ms<946684800000LL||ms>4102444800000LL)throw std::runtime_error("Google returned a time outside 2000-2100.");
    return ms;
}
inline std::int64_t ntpSample(const NtpPacket& request,const NtpPacket& response,std::uint64_t roundTripMs) {
    int version=(response[0]>>3)&7;
    if((response[0]&7)!=4||(version!=3&&version!=4)||(response[0]>>6)==3||response[1]==0||response[1]>15)
        throw std::runtime_error("Google time server is not synchronized.");
    if(!std::equal(request.begin()+40,request.end(),response.begin()+24))throw std::runtime_error("Google time response did not match the request.");
    auto received=ntpTimestamp(response.data()+32),sent=ntpTimestamp(response.data()+40);
    if(roundTripMs>4000||sent<received||sent-received>static_cast<std::int64_t>(roundTripMs)+20)
        throw std::runtime_error("Google time response was delayed. Try syncing again.");
    auto delay=std::max<std::int64_t>(0,static_cast<std::int64_t>(roundTripMs)-(sent-received));
    return sent+delay/2;
}
class NetworkTimeAnchor {
    std::int64_t utc_=0;
    std::uint64_t tick_=0;
public:
    bool available()const{return utc_!=0;}
    void set(std::int64_t utcMs,std::uint64_t ticks){utc_=utcMs;tick_=ticks;}
    std::uint64_t age(std::uint64_t ticks)const{return ticks>=tick_?ticks-tick_:0;}
    std::int64_t now(std::uint64_t ticks)const{return utc_+static_cast<std::int64_t>(age(ticks));}
};
}
