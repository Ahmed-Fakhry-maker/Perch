#pragma once
#include "civil_calendar.h"
#include <map>
#include <string>

namespace dayapp { namespace prayer {
// Which of the five prayers were prayed, by local day. Saved as text, one day a line, such as
// "2026-12-22 11010" for Fajr, Dhuhr and Maghrib. Days with nothing marked are not kept.
class PrayerLog {
    std::map<int, unsigned> days_; // civil day number -> one bit per prayer, Fajr first
public:
    static constexpr int prayers = 5;
    bool prayed(int day, int prayer) const {
        auto found = days_.find(day);
        return prayer >= 0 && prayer < prayers && found != days_.end() && (found->second >> prayer & 1u);
    }
    void set(int day, int prayer, bool on) {
        if (prayer < 0 || prayer >= prayers) return;
        unsigned& mask = days_[day];
        mask = on ? mask | 1u << prayer : mask & ~(1u << prayer);
        if (!mask) days_.erase(day);
    }
    int count(int day) const {
        int total = 0;
        for (int i = 0; i < prayers; ++i) total += prayed(day, i);
        return total;
    }
    // Days in a row with all five, up to today. An unfinished today does not break it.
    int streak(int today) const {
        int day = count(today) == prayers ? today : today - 1, length = 0;
        while (count(day) == prayers) { ++length; --day; }
        return length;
    }
    std::wstring save() const {
        std::wstring text;
        for (const auto& day : days_) {
            text += civil::iso(civil::gregorianDate(day.first)) + L" ";
            for (int i = 0; i < prayers; ++i) text += day.second >> i & 1u ? L'1' : L'0';
            text += L"\n";
        }
        return text;
    }
    // Lines that are not understood are left out, so a damaged file still loads what it can.
    static PrayerLog load(const std::wstring& text) {
        PrayerLog log; std::wstring line;
        for (wchar_t c : text + L"\n") {
            if (c != L'\n') { if (c != L'\r' && c != 0xFEFF) line += c; continue; }
            civil::Date date{};
            bool marks = line.size() == 16 && line.find_first_not_of(L"01", 11) == std::wstring::npos;
            if (marks && line[10] == L' ' && civil::parseISO(line.substr(0, 10), date)) {
                int day = civil::gregorianDay(date);
                for (int i = 0; i < prayers; ++i) if (line[11 + i] == L'1') log.set(day, i, true);
            }
            line.clear();
        }
        return log;
    }
};
} }
