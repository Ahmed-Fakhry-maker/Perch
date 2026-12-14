#pragma once
#include "../domain/prayer_times.h"

namespace dayapp { namespace prayer {
// Reminder setting: 0 is off, -1 is at prayer time, otherwise minutes before.
constexpr int atPrayerTime=-1;
constexpr int lateAllowance=120; // seconds
struct ReminderState {
    std::array<std::int64_t,Count> delivered{};

    Next due(const Schedule& schedule,std::int64_t now,int minutes) const {
        Next result;
        if(!minutes)return result;
        const int lead=minutes<0?0:minutes*60;
        for(const Day* day:{&schedule.previous,&schedule.today,&schedule.tomorrow}) {
            if(!day->available)continue;
            for(int i=0;i<Count;++i) {
                auto time=day->utc[i];
                // Never announce a prayer long after it started, including after resume.
                if((lead?time>now:now<time+lateAllowance)&&now>=time-lead&&
                   time>delivered[i]&&(result.index<0||time<result.utc))result={i,time};
            }
        }
        return result;
    }
    void acknowledge(Next event) {
        if(event.index>=0&&event.index<Count)
            delivered[event.index]=std::max(delivered[event.index],event.utc);
    }
};

// Weekly Surat Al-Kahf reminder, in the selected city's local day. It stays due
// until Maghrib, when the Islamic day ends, so a late start still reminds.
constexpr int kahfHour=9;
inline bool kahfDue(const Schedule& schedule,int day,int hour,std::int64_t now,int deliveredDay) {
    return civil::weekday(day)==5&&hour>=kahfHour&&day!=deliveredDay&&
        (!schedule.today.available||now<schedule.today.utc[Maghrib]);
}
} }
