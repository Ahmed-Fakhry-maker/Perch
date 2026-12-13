#pragma once
#define PICOJSON_USE_LOCALE 0
#include "../../third_party/picojson/picojson.h"
#include "../platform/task_time.h"
#include "../application/calendar_sync.h"
#include <cctype>
#ifndef WC_ERR_INVALID_CHARS
#define WC_ERR_INVALID_CHARS 0x80
#endif

namespace dayapp {
inline std::string toUtf8(const std::wstring& value) {
    if(value.empty()) return {};
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),nullptr,0,nullptr,nullptr);
    if(!n) throw std::runtime_error("Text contains an invalid Unicode character.");
    std::string out(n,'\0');WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),&out[0],n,nullptr,nullptr);return out;
}
inline picojson::value parseCalendarJson(const std::string& text) {
    if(text.size()>1024*1024) throw std::runtime_error("Google returned an oversized response.");
    int depth=0;bool quoted=false,escape=false;
    for(unsigned char c:text) {
        if(quoted) {if(escape)escape=false;else if(c=='\\')escape=true;else if(c=='"')quoted=false;}
        else if(c=='"')quoted=true;
        else if(c=='{'||c=='[') {if(++depth>32)throw std::runtime_error("JSON nesting limit exceeded.");}
        else if(c=='}'||c==']') --depth;
    }
    picojson::value result;std::string error;
    auto end=picojson::parse(result,text.begin(),text.end(),&error);
    while(end!=text.end() && std::isspace(static_cast<unsigned char>(*end)))++end;
    if(!error.empty() || end!=text.end()) throw std::runtime_error("Google returned invalid JSON.");
    return result;
}
inline std::string jsonText(const picojson::value& v,const std::string& name) {
    if(!v.is<picojson::object>())return {};
    const auto& p=v.get(name);return p.is<std::string>()?p.get<std::string>():std::string{};
}
inline picojson::value jsonString(const std::wstring& v) {return picojson::value(toUtf8(v));}
inline std::string calendarUtc(std::int64_t seconds) {
    ULARGE_INTEGER ticks{};ticks.QuadPart=(static_cast<unsigned long long>(seconds)+11644473600ULL)*10000000ULL;
    FILETIME ft{ticks.LowPart,ticks.HighPart};SYSTEMTIME t{};
    if(!FileTimeToSystemTime(&ft,&t))throw std::runtime_error("Invalid Calendar event time.");
    char out[32]{};std::snprintf(out,sizeof(out),"%04u-%02u-%02uT%02u:%02u:%02uZ",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond);return out;
}
inline std::string calendarEventJson(const CalendarWork& w,bool includeId) {
    picojson::object event;
    if(includeId)event["id"]=jsonString(w.eventId);
    event["summary"]=jsonString(w.task.title);
    event["start"]=picojson::value(picojson::object{{"dateTime",picojson::value(calendarUtc(w.task.dueAt))}});
    event["end"]=picojson::value(picojson::object{{"dateTime",picojson::value(calendarUtc(w.task.dueAt+900))}});
    event["transparency"]=picojson::value(std::string("transparent"));
    event["visibility"]=picojson::value(std::string("private"));
    picojson::object reminder{{"method",picojson::value(std::string("popup"))},{"minutes",picojson::value(static_cast<double>(w.task.reminderMinutes))}};
    event["reminders"]=picojson::value(picojson::object{{"useDefault",picojson::value(false)},{"overrides",picojson::value(picojson::array{picojson::value(reminder)})}});
    picojson::object ownership{{"perchDatabase",jsonString(w.databaseId)},{"perchTask",jsonString(number(w.task.id))}};
    event["extendedProperties"]=picojson::value(picojson::object{{"private",picojson::value(ownership)}});
    return picojson::value(event).serialize();
}
inline bool calendarOwnsEvent(const picojson::value& v,const CalendarWork& w) {
    if(!v.is<picojson::object>() || !v.get("extendedProperties").is<picojson::object>())return false;
    const auto& p=v.get("extendedProperties").get("private");
    return jsonText(p,"perchDatabase")==toUtf8(w.databaseId) && jsonText(p,"perchTask")==toUtf8(number(w.task.id));
}
inline std::pair<std::wstring,std::wstring> googleDesktopClient(const std::string& text) {
    auto json=parseCalendarJson(text);
    if(!json.is<picojson::object>()||!json.get("installed").is<picojson::object>())throw std::runtime_error("Choose a Desktop app OAuth client file, rather than a Web app or service account file.");
    const auto& installed=json.get("installed");auto id=jsonText(installed,"client_id");const std::string suffix=".apps.googleusercontent.com";
    if(id.size()<=suffix.size()||id.size()>512||id.compare(id.size()-suffix.size(),suffix.size(),suffix)!=0)throw std::runtime_error("The file does not contain a valid Google Desktop client ID.");
    return {fromUtf8(id),fromUtf8(jsonText(installed,"client_secret"))};
}
inline std::string urlEncode(const std::string& text) {
    const char hex[]="0123456789ABCDEF";std::string out;
    for(unsigned char c:text) {
        if((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='~')out+=static_cast<char>(c);
        else {out+='%';out+=hex[c>>4];out+=hex[c&15];}
    }
    return out;
}
}
