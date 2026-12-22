#pragma once
#include "umm_al_qura.h"
#include <cmath>
#include <cstdint>
#include <limits>

namespace dayapp { namespace prayer {
enum Prayer { Fajr, Dhuhr, Asr, Maghrib, Isha, Count };
// Saved by number: new methods go at the end.
enum Method { Automatic, WorldLeague, Egyptian, NorthAmerica, Karachi, UmmAlQura, Diyanet, Kuwait, Qatar, Tehran, MethodCount };
inline Method methodFor(const std::string& country) {
    if(country=="EG")return Egyptian;
    if(country=="SA")return UmmAlQura;
    if(country=="TR")return Diyanet;
    if(country=="KW")return Kuwait;
    if(country=="QA")return Qatar;
    if(country=="IR")return Tehran;
    if(country=="US"||country=="CA")return NorthAmerica;
    if(country=="PK"||country=="IN"||country=="BD")return Karachi;
    return WorldLeague;
}
struct Settings {
    double latitude,longitude;
    Method method;
    bool hanafi;
};
struct Day {
    std::array<std::int64_t,Count> utc{};
    bool available=false,adjusted=false;
};
struct Next {
    int index=-1;
    std::int64_t utc=0;
};
struct Schedule {
    Day previous,today,tomorrow;
    Next next(std::int64_t now) const {
        // A summer Isha can fall after local midnight. Compare instants, not clock labels.
        Next result;
        for(const Day* day:{&previous,&today,&tomorrow}) {
            if(!day->available)continue;
            for(int i=0;i<Count;++i) {
                auto time=day->utc[i];
                if(time>now&&(result.index<0||time<result.utc))result={i,time};
            }
        }
        return result;
    }
};

namespace solar {
// US Naval Observatory solar coordinates and the hour-angle equations described
// at https://praytimes.org/docs/calculation. All event hours are relative to UTC
// midnight on the requested Gregorian date and may be outside [0,24).
constexpr double radians=3.14159265358979323846/180;
struct Position { double noon,declination; };
inline Position position(int day,double hour,double longitude) {
    double d=day-2451545+(hour-12)/24;
    double anomaly=(357.529+0.98560028*d)*radians;
    double mean=280.459+0.98564736*d;
    double ecliptic=(mean+1.915*std::sin(anomaly)+0.020*std::sin(2*anomaly))*radians;
    double tilt=(23.439-0.00000036*d)*radians;
    double ascension=std::atan2(std::cos(tilt)*std::sin(ecliptic),std::cos(ecliptic))/radians;
    double equation=std::remainder(mean-ascension,360.0)/15;
    return {12-longitude/15-equation,std::asin(std::sin(tilt)*std::sin(ecliptic))};
}
struct Sun {
    double latitude,longitude;
    double event(int day,double altitude,int direction,int shadow=0) const {
        double hour=12-longitude/15;
        for(int pass=0;pass<3;++pass) {
            auto p=position(day,hour,longitude);
            if(!direction)return p.noon;
            double target=shadow?std::atan(1/(shadow+std::tan(std::abs(latitude-p.declination)))):altitude*radians;
            double cosine=(std::sin(target)-std::sin(latitude)*std::sin(p.declination))/
                          (std::cos(latitude)*std::cos(p.declination));
            if(std::abs(cosine)>1)return std::numeric_limits<double>::quiet_NaN();
            hour=p.noon+direction*std::acos(cosine)/(15*radians);
        }
        return hour;
    }
};
}

inline Day calculate(int day,int offsetMinutes,Settings settings) {
    Day result;
    if(!(std::abs(settings.latitude)<90&&std::abs(settings.longitude)<=180)||
       settings.method<=Automatic||settings.method>=MethodCount)return result;
    // Choose the right solar cycle for places across the date line (e.g. Samoa).
    double longitude=settings.longitude+360*std::round((offsetMinutes-4*settings.longitude)/1440);
    solar::Sun sun{settings.latitude*solar::radians,longitude};
    double sunrise=sun.event(day,-.833,-1),sunset=sun.event(day,-.833,1);
    if(!std::isfinite(sunrise)||!std::isfinite(sunset))return result;

    double dawnAngle=18,nightAngle=17,duskAngle=0; // dusk: Maghrib once the sun is this far below the horizon
    double nightAfter=0;                            // Isha this many hours after Maghrib, instead of an angle
    int minutes[Count]={0,1,0,0,0};                 // added to each time, as the method's timetables do
    switch(settings.method) {
    case Egyptian:dawnAngle=19.5;nightAngle=17.5;break;
    case NorthAmerica:dawnAngle=nightAngle=15;break;
    case Karachi:nightAngle=18;break;
    case UmmAlQura:dawnAngle=18.5;break;
    case Diyanet:minutes[Dhuhr]=5;minutes[Asr]=4;minutes[Maghrib]=7;break; // Diyanet's published safety minutes
    case Kuwait:nightAngle=17.5;break;
    case Qatar:nightAfter=1.5;break;
    case Tehran:dawnAngle=17.7;nightAngle=14;duskAngle=4.5;break;
    default:break;
    }
    // Limit twilight to the angle's share of its actual night at high latitudes.
    double dawn=sun.event(day,-dawnAngle,-1);
    double earliest=sunrise-(24+sunrise-sun.event(day-1,-.833,1))*dawnAngle/60;
    if(!std::isfinite(dawn)||dawn<earliest){dawn=earliest;result.adjusted=true;}
    double darkness=24+sun.event(day+1,-.833,-1)-sunset;
    double dusk=sunset;
    if(duskAngle) {
        dusk=sun.event(day,-duskAngle,1);
        double latest=sunset+darkness*duskAngle/60;
        if(!std::isfinite(dusk)||dusk>latest){dusk=latest;result.adjusted=true;}
    }
    double night;
    if(settings.method==UmmAlQura) {
        // At sunset the next Hijri day begins.
        if(!ummalqura::supported(day+1))return result;
        night=sunset+(ummalqura::fromDay(day+1).month==9?2:1.5);
    } else if(nightAfter) {
        night=sunset+nightAfter;
    } else {
        night=sun.event(day,-nightAngle,1);
        double latest=sunset+darkness*nightAngle/60;
        if(!std::isfinite(night)||night>latest){night=latest;result.adjusted=true;}
    }
    double hours[]={dawn,sun.event(day,0,0),sun.event(day,0,1,settings.hanafi?2:1),dusk,night};
    for(int i=0;i<Count;++i)hours[i]+=minutes[i]/60.0;
    auto midnight=static_cast<std::int64_t>(day-civil::gregorianDay({1970,1,1}))*86400;
    for(int i=0;i<Count;++i) {
        if(!std::isfinite(hours[i]))return {};
        result.utc[i]=midnight+std::lround(hours[i]*60)*60;
        if(i&&result.utc[i]<=result.utc[i-1])return {};
    }
    result.available=true;
    return result;
}
inline Schedule schedule(int day,int offsetMinutes,Settings settings) {
    return {calculate(day-1,offsetMinutes,settings),calculate(day,offsetMinutes,settings),
            calculate(day+1,offsetMinutes,settings)};
}

// Ramadan by the Umm al-Qura calendar. Where the month is begun by a local sighting, the
// adjustment moves it: -1 when it starts a day later than in Makkah, +1 a day earlier.
constexpr int maximumAdjustment=2;
inline bool fastingDay(int day,int adjustment=0) {
    int hijri=day+adjustment;
    return std::abs(adjustment)<=maximumAdjustment&&ummalqura::supported(hijri)&&ummalqura::fromDay(hijri).month==9;
}
// A fast runs from Fajr, when suhoor ends, until Maghrib, when it is broken. This is what a fasting
// person waits for at this moment: the end of suhoor before Fajr, then the iftar.
// Empty outside Ramadan and after the last iftar.
struct FastingMoment {
    bool iftar=false;
    std::int64_t utc=0;
    explicit operator bool() const {return utc!=0;}
};
inline FastingMoment nextFastingMoment(const Schedule& times,int today,std::int64_t now,int adjustment=0) {
    FastingMoment result;
    const Day* days[]={&times.today,&times.tomorrow};
    for(int i=0;i<2;++i) {
        const Day& day=*days[i];
        if(!day.available||!fastingDay(today+i,adjustment))continue;
        if(now<day.utc[Fajr]){result.utc=day.utc[Fajr];return result;}
        if(now<day.utc[Maghrib]){result.iftar=true;result.utc=day.utc[Maghrib];return result;}
    }
    return result;
}
} }
