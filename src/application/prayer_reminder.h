#pragma once
#include "../domain/prayer_times.h"

namespace dayapp { namespace prayer {
struct ReminderState {
    std::array<std::int64_t,Count> delivered{};

    Next due(const Schedule& schedule,std::int64_t now,int minutes) const {
        Next result;
        if(minutes<=0)return result;
        for(const Day* day:{&schedule.previous,&schedule.today,&schedule.tomorrow}) {
            if(!day->available)continue;
            for(int i=0;i<Count;++i) {
                auto time=day->utc[i];
                // Never announce a prayer that has already started, including after resume.
                if(time>now&&now>=time-static_cast<std::int64_t>(minutes)*60&&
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
} }
