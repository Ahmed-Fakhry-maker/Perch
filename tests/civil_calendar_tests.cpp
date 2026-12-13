#include "../src/domain/civil_calendar.h"
#include "../src/domain/umm_al_qura.h"
#include <iostream>
#include <fstream>
#include <stdexcept>

using namespace dayapp::civil;
void expect(bool value,const char* message){if(!value)throw std::runtime_error(message);}
bool same(Date a,Date b){return a.year==b.year&&a.month==b.month&&a.day==b.day;}
int main(int argc,char** argv) {
    try {
        expect(gregorianDay({2000,1,1})==2451545,"Gregorian reference JDN");
        expect(weekday(gregorianDay({2000,1,1}))==6,"Gregorian reference weekday (Saturday)");
        namespace umm=dayapp::ummalqura;
        expect(same(umm::fromDay(gregorianDay({1900,4,30})),{1318,1,1}),"First Umm al-Qura date");
        expect(same(umm::fromDay(gregorianDay({2077,11,16})),{1500,12,30}),"Last Umm al-Qura date");
        expect(same(umm::fromDay(gregorianDay({2026,12,10})),{1448,7,1}),"10 December 2026 is 1 Rajab 1448 (Umm al-Qura)");
        expect(same(umm::fromDay(gregorianDay({2026,2,18})),{1447,9,1}),"Ramadan 1447 reference");
        expect(!umm::supported(gregorianDay({1900,4,29}))&&!umm::supported(gregorianDay({2077,11,17})),"No civil-calendar fallback outside Umm al-Qura data");
        bool rejected=false;try{umm::fromDay(gregorianDay({2077,11,17}));}catch(const std::invalid_argument&){rejected=true;}expect(rejected,"Out-of-range conversion rejected");
        expect(monthDays(2000,2)==29&&monthDays(1900,2)==28,"Gregorian century leap rule");
        Date parsed{};
        expect(parseISO(L"2000-02-29",parsed)&&same(parsed,{2000,2,29}),"Gregorian date entry");
        for(auto text:{L"2026-02-29",L"2026-13-01",L"2026-00-01",L"2026-12-00",L"2026-1-01",L"2026/12/10",L"1970-12-31",L"3000-01-01",L"abcd-ef-gh"})expect(!parseISO(text,parsed),"Invalid or out-of-range date rejected");
        int count=0;
        for(int day=gregorianDay({1971,1,1});day<=gregorianDay({2999,12,31});++day) {
            auto greg=gregorianDate(day);
            expect(gregorianDay(greg)==day,"Gregorian round-trip across task range");
            expect(greg.month>=1&&greg.month<=12&&greg.day>=1&&greg.day<=monthDays(greg.year,greg.month),"Valid Gregorian date");
            ++count;
        }
        int paired=0;
        for(int day=umm::yearStarts().front();day<umm::yearStarts().back();++day){auto hijri=umm::fromDay(day);expect(umm::toDay(hijri)==day,"Umm al-Qura round-trip");expect(hijri.day>=1&&hijri.day<=umm::monthDays(hijri.year,hijri.month),"Valid Umm al-Qura month length");++paired;}
        int references=0;
        if(argc>1){std::ifstream input(argv[1]);expect(input.good(),"Open .NET reference dates");std::string line;while(std::getline(input,line)){for(auto& c:line)if(c==',')c=' ';std::istringstream row(line);Date greg{},hijri{};expect(static_cast<bool>(row>>greg.year>>greg.month>>greg.day>>hijri.year>>hijri.month>>hijri.day),"Read .NET reference row");expect(same(umm::fromDay(gregorianDay(greg)),hijri),"Umm al-Qura matches .NET reference");++references;}expect(references==4392,"Every month boundary compared with .NET");}
        std::cout<<"PASS: "<<count<<" Gregorian dates, "<<paired<<" Umm al-Qura dates, "<<references<<" .NET reference boundaries.\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}
}
