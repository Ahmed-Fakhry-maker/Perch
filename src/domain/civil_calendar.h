#pragma once
#include <iomanip>
#include <sstream>
#include <string>

namespace dayapp { namespace civil {
struct Date { int year, month, day; };
inline std::wstring number(int value) { std::wostringstream out;out<<value;return out.str(); }
inline bool gregorianLeap(int year) { return year%4==0 && (year%100!=0 || year%400==0); }
inline int monthDays(int year,int month) {
    const int days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    return days[month-1]+(month==2&&gregorianLeap(year)?1:0);
}
inline int gregorianDay(Date date) {
    int a=(14-date.month)/12,y=date.year+4800-a,m=date.month+12*a-3;
    return date.day+(153*m+2)/5+365*y+y/4-y/100+y/400-32045;
}
inline Date gregorianDate(int day) {
    int a=day+32044,b=(4*a+3)/146097,c=a-146097*b/4;
    int d=(4*c+3)/1461,e=c-1461*d/4,m=(5*e+2)/153;
    return {100*b+d-4800+m/10,m+3-12*(m/10),e-(153*m+2)/5+1};
}
inline int weekday(int day) { return (day+1)%7; } // Sunday = 0
inline const wchar_t* monthName(int month,bool hijri=false) {
    static const wchar_t* gregorian[]={L"January",L"February",L"March",L"April",L"May",L"June",L"July",L"August",L"September",L"October",L"November",L"December"};
    static const wchar_t* islamic[]={L"Muharram",L"Safar",L"Rabi al-Awwal",L"Rabi al-Thani",L"Jumada al-Ula",L"Jumada al-Thani",L"Rajab",L"Sha'ban",L"Ramadan",L"Shawwal",L"Dhu al-Qi'dah",L"Dhu al-Hijjah"};
    return hijri?islamic[month-1]:gregorian[month-1];
}
inline std::wstring iso(Date date) {
    std::wostringstream out;
    out<<std::setfill(L'0')<<std::setw(4)<<date.year<<L'-'<<std::setw(2)<<date.month<<L'-'<<std::setw(2)<<date.day;
    return out.str();
}
inline bool parseISO(const std::wstring& text,Date& result) {
    if(text.size()!=10||text[4]!=L'-'||text[7]!=L'-')return false;
    int values[3]{};int part=0;
    for(int i=0;i<10;++i){if(i==4||i==7){++part;continue;}if(text[i]<L'0'||text[i]>L'9')return false;values[part]=values[part]*10+text[i]-L'0';}
    Date parsed{values[0],values[1],values[2]};
    if(parsed.year<1971||parsed.year>2999||parsed.month<1||parsed.month>12||parsed.day<1||parsed.day>monthDays(parsed.year,parsed.month))return false;
    result=parsed;return true;
}
inline std::wstring longDate(Date date,bool hijri=false) {
    return number(date.day)+L" "+monthName(date.month,hijri)+L" "+number(date.year)+(hijri?L" AH":L"");
}
} }
