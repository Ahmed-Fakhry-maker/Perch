#include "prayer_location.h"
#include <cstring>

namespace dayapp { namespace prayer {
namespace {
// Only materialize the displayed results. The full city index stays in the
// executable's read-only resource mapping, ordered by population. Its first line
// names each Windows time zone once; a city row ends with its zone's number.
struct CityList { const char* zones; const char* rows; const char* end; };
const CityList& cityList() {
    static const CityList list=[] {
        auto resource=FindResourceW(nullptr,MAKEINTRESOURCEW(2),RT_RCDATA);
        auto begin=static_cast<const char*>(LockResource(LoadResource(nullptr,resource)));
        if(!begin)throw std::runtime_error("The offline city list could not be loaded.");
        auto end=begin+SizeofResource(nullptr,resource);
        auto zones=static_cast<const char*>(std::memchr(begin,'\n',end-begin));
        if(!zones)throw std::runtime_error("Invalid city data.");
        return CityList{begin,zones+1,end};
    }();
    return list;
}
std::string zoneName(int number) {
    auto& list=cityList();
    auto zone=list.zones,stop=list.rows-1;
    for(int i=0;i<number;++i) {
        zone=std::find(zone,stop,'\t');
        if(zone==stop)throw std::runtime_error("Invalid city data.");
        ++zone;
    }
    auto next=std::find(zone,stop,'\t');
    if(number<0||zone==next)throw std::runtime_error("Invalid city data.");
    return std::string(zone,next);
}
template<class Match>
void scan(Match match) {
    auto& list=cityList();
    auto row=list.rows,end=list.end;
    while(row<end) {
        auto line=static_cast<const char*>(std::memchr(row,'\n',end-row));
        if(!line)break;
        auto name=std::find(row,line,'\t');
        if(name!=line&&!match(row,name+1,line))break;
        row=line+1;
    }
}
City parse(const char* row,const char* end) {
    std::istringstream fields(std::string(row,end));
    City city;
    std::string name;
    int zone=-1;
    fields>>city.id;
    fields.get();
    std::getline(fields,name,'\t');
    fields>>city.country>>city.latitude>>city.longitude>>zone;
    if(!fields||name.empty())throw std::runtime_error("Invalid city data.");
    city.name=fromUtf8(name);
    city.zone=fromUtf8(zoneName(zone));
    return city;
}
}

std::vector<City> findCities(const std::wstring& search) {
    std::vector<City> prefix,other;
    auto first=search.find_first_not_of(L" \t");
    if(first==std::wstring::npos)return {};
    auto query=search.substr(first,search.find_last_not_of(L" \t")-first+1);
    auto equal=[](unsigned char a,wchar_t b) {
        auto lower=[](int c){return c>='A'&&c<='Z'?c+32:c;};
        return lower(a)==lower(b);
    };
    constexpr std::size_t limit=40;
    scan([&](const char* row,const char* name,const char* end) {
        auto stop=std::find(name,end,'\t');
        auto found=std::search(name,stop,query.begin(),query.end(),equal);
        if(found==name||(found!=stop&&found[-1]=='('))prefix.push_back(parse(row,end));
        else if(found!=stop&&other.size()<limit)other.push_back(parse(row,end));
        return prefix.size()<limit;
    });
    prefix.insert(prefix.end(),other.begin(),other.begin()+std::min(other.size(),limit-prefix.size()));
    return prefix;
}

Preference loadPreference(const std::wstring& file) {
    wchar_t buffer[96]{};
    if(!GetPrivateProfileStringW(L"Prayer",L"Location",L"",buffer,96,file.c_str()))return {};
    std::wistringstream input(buffer);
    int id,method,hanafi;
    wchar_t extra;
    if(!(input>>id>>method>>hanafi)||input>>extra||id<=0||method<0||method>=MethodCount||
       (hanafi!=0&&hanafi!=1))return {};
    Preference choice;
    std::string key=std::to_string(id)+"\t";
    scan([&](const char* row,const char* name,const char* end) {
        if(!std::equal(row,name,key.begin(),key.end()))return true;
        choice={parse(row,end),static_cast<Method>(method),hanafi!=0};
        return false;
    });
    auto timing=[&](const wchar_t* name) {
        int minutes=static_cast<int>(GetPrivateProfileIntW(L"Prayer",name,15,file.c_str())); // negative values survive the cast
        return minutes==atPrayerTime||minutes==0||minutes==5||minutes==10||minutes==15||minutes==30?minutes:15;
    };
    choice.reminderMinutes=timing(L"ReminderMinutes");
    int last=timing(L"LastReminderMinutes");
    choice.lastReminder=choice.reminderMinutes?choice.reminderMinutes:last?last:15;
    choice.kahf=GetPrivateProfileIntW(L"Prayer",L"KahfReminder",1,file.c_str())!=0;
    choice.kahfDay=static_cast<int>(GetPrivateProfileIntW(L"Prayer",L"KahfDelivered",0,file.c_str()));
    choice.ramadan=GetPrivateProfileIntW(L"Prayer",L"RamadanTimes",1,file.c_str())!=0;
    int adjustment=static_cast<int>(GetPrivateProfileIntW(L"Prayer",L"HijriAdjustment",0,file.c_str()));
    choice.hijriAdjustment=std::abs(adjustment)<=maximumAdjustment?adjustment:0;
    for(int i=0;i<Count;++i) {
        wchar_t delivery[64]{};
        auto key=L"Delivered"+number(i);
        GetPrivateProfileStringW(L"Prayer",key.c_str(),L"0",delivery,64,file.c_str());
        std::wistringstream input(delivery);
        std::int64_t value=0;
        if((input>>value)&&value>0)choice.reminders.delivered[i]=value;
    }
    return choice;
}
void savePreference(const std::wstring& file,const Preference& choice) {
    std::wstring value=number(choice.city.id)+L" "+number(static_cast<int>(choice.method))+L" "+number(choice.hanafi);
    if(!WritePrivateProfileStringW(L"Prayer",L"ReminderMinutes",number(choice.reminderMinutes).c_str(),file.c_str())||
       !WritePrivateProfileStringW(L"Prayer",L"LastReminderMinutes",number(choice.reminderMinutes?choice.reminderMinutes:choice.lastReminder).c_str(),file.c_str())||
       !WritePrivateProfileStringW(L"Prayer",L"KahfReminder",choice.kahf?L"1":L"0",file.c_str())||
       !WritePrivateProfileStringW(L"Prayer",L"RamadanTimes",choice.ramadan?L"1":L"0",file.c_str())||
       !WritePrivateProfileStringW(L"Prayer",L"HijriAdjustment",number(choice.hijriAdjustment).c_str(),file.c_str())||
       !WritePrivateProfileStringW(L"Prayer",L"Location",choice.city.id?value.c_str():nullptr,file.c_str()))
        throw std::runtime_error("Could not save the location. Check that your data folder is writable.");
}
void savePrayerDelivery(const std::wstring& file,int index,std::int64_t utc) {
    auto key=L"Delivered"+number(index),value=number(utc);
    if(!WritePrivateProfileStringW(L"Prayer",key.c_str(),value.c_str(),file.c_str()))
        throw std::runtime_error("Could not save the prayer reminder. Check that your data folder is writable.");
}
void saveKahfDelivery(const std::wstring& file,int day) {
    if(!WritePrivateProfileStringW(L"Prayer",L"KahfDelivered",number(day).c_str(),file.c_str()))
        throw std::runtime_error("Could not save the Surat Al-Kahf reminder. Check that your data folder is writable.");
}

void CityClock::select(const std::wstring& name) {
    static_assert(sizeof(Zone)==432,"Unexpected Windows time zone layout");
    using Enumerate=DWORD(WINAPI*)(DWORD,Zone*);
    constexpr DWORD system32Only=0x00000800; // LOAD_LIBRARY_SEARCH_SYSTEM32
    auto library=LoadLibraryExW(L"advapi32.dll",nullptr,system32Only);
    if(!library)throw std::runtime_error("Windows time zone data is unavailable.");
    auto enumerate=reinterpret_cast<Enumerate>(GetProcAddress(library,"EnumDynamicTimeZoneInformation"));
    Zone candidate{};
    for(DWORD i=0;enumerate&&enumerate(i,&candidate)==ERROR_SUCCESS;++i) {
        if(name==candidate.key){zone=candidate;FreeLibrary(library);return;}
    }
    FreeLibrary(library);
    throw std::runtime_error("Windows does not have this city's time zone. Update Windows or select another city.");
}
SYSTEMTIME CityClock::local(std::int64_t seconds) const {
    using Convert=BOOL(WINAPI*)(const Zone*,const SYSTEMTIME*,SYSTEMTIME*);
    static auto convert=reinterpret_cast<Convert>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"SystemTimeToTzSpecificLocalTimeEx"));
    ULARGE_INTEGER ticks{};
    ticks.QuadPart=(seconds+11644473600LL)*10000000ULL;
    FILETIME file{ticks.LowPart,ticks.HighPart};
    SYSTEMTIME utc{},local{};
    if(!convert||!zone.key[0]||!FileTimeToSystemTime(&file,&utc)||!convert(&zone,&utc,&local))
        throw std::runtime_error("Could not read the local time for this city.");
    return local;
}
} }
