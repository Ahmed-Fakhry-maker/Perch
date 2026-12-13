#pragma once
#include "calendar_sync.h"

namespace dayapp {
class CalendarGateway {
public:
    virtual ~CalendarGateway()=default;
    virtual CalendarConnection authorize(const CalendarConfig&,const CalendarConnection&)=0;
    virtual CalendarResult synchronize(const CalendarConfig&,const CalendarWork&,std::int64_t now)=0;
    virtual void disconnect(const CalendarConfig&,const CalendarConnection&)=0;
    virtual void cancel()=0;
    virtual void reset()=0;
    virtual bool hasCredentials(const CalendarConfig&,const CalendarConnection&)=0;
};
}
