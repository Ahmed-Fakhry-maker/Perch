#pragma once
#include "windows_util.h"
#include "../domain/prayer_times.h"
#include "../application/prayer_reminder.h"
#include <vector>

namespace dayapp { namespace prayer {
struct City {
    int id=0;
    std::wstring name,zone;
    std::string country;
    double latitude=0,longitude=0;
};
struct Preference {
    City city;
    Method method=Automatic;
    bool hanafi=false;
    int reminderMinutes=15;
    ReminderState reminders{};
    bool kahf=true;
    int kahfDay=0; // Last Friday answered, as a civil day number.
    int lastReminder=15; // The timing to return to when reminders are turned on again.
    bool ramadan=true;   // suhoor and iftar times replace the next prayer during Ramadan
    int hijriAdjustment=0; // days, for a Ramadan begun by local sighting
    Settings settings() const {
        return {city.latitude,city.longitude,method==Automatic?methodFor(city.country):method,hanafi};
    }
};
std::vector<City> findCities(const std::wstring& search);
Preference loadPreference(const std::wstring& file);
void savePreference(const std::wstring& file,const Preference& choice);
void savePrayerDelivery(const std::wstring& file,int index,std::int64_t utc);
void saveKahfDelivery(const std::wstring& file,int day);

class CityClock {
    // DYNAMIC_TIME_ZONE_INFORMATION layout for the older MinGW SDK.
    struct Zone {
        TIME_ZONE_INFORMATION rules;
        WCHAR key[128];
        BOOLEAN disabled;
    } zone{};
public:
    void select(const std::wstring& name);
    SYSTEMTIME local(std::int64_t utcSeconds) const;
};
} }
