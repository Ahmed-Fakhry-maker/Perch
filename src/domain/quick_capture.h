#pragma once
#include "civil_calendar.h"
#include <algorithm>
#include <cwctype>
#include <initializer_list>
#include <string>
#include <vector>

namespace dayapp { namespace capture {
// Offline parser for one line of English or Arabic. It only suggests: the caller shows
// every result for review, and removing a suggestion puts its words back in the title.
struct Options { bool ignoreWhen = false, ignoreImportant = false; };
struct Suggestion {
    std::wstring title;
    bool important = false;
    bool hasDate = false, hasTime = false;
    bool conflict = false; // two different dates or times
    bool invalid = false;  // looks like a date or time that does not exist
    civil::Date date{0, 0, 0};
    int hour = 0, minute = 0, second = 0;
    bool any() const { return important || hasDate || hasTime || invalid; }
};
namespace detail {
struct Word {
    std::size_t start, end;
    std::wstring text;
    bool used;
};
inline std::wstring normalize(const std::wstring& input) {
    std::wstring out;
    for (wchar_t c : input) {
        if (c >= 0x0660 && c <= 0x0669) c = static_cast<wchar_t>(L'0' + c - 0x0660);      // Arabic-Indic
        else if (c >= 0x06F0 && c <= 0x06F9) c = static_cast<wchar_t>(L'0' + c - 0x06F0); // Persian
        else if ((c >= 0x064B && c <= 0x0652) || c == 0x0640 || (c >= 0x200B && c <= 0x200F) || (c >= 0x202A && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069)) continue;
        else if (c == 0x0623 || c == 0x0625 || c == 0x0622) c = 0x0627;                  // alef forms
        else if (c == 0x0649) c = 0x064A;                                                 // final ya
        out += static_cast<wchar_t>(std::towlower(c));
    }
    while (!out.empty() && (out.back() == L',' || out.back() == L';' || out.back() == 0x060C || out.back() == L'.')) out.pop_back();
    return out;
}
inline bool digits(const std::wstring& text, int& value, std::size_t longest = 4) {
    if (text.empty() || text.size() > longest) return false;
    value = 0;
    for (wchar_t c : text) {
        if (c < L'0' || c > L'9') return false;
        value = value * 10 + c - L'0';
    }
    return true;
}
inline std::vector<std::wstring> split(const std::wstring& text, wchar_t separator) {
    std::vector<std::wstring> parts(1);
    for (wchar_t c : text) if (c == separator) parts.emplace_back(); else parts.back() += c;
    return parts;
}
// 1 = morning, 2 = evening, 0 = neither.
inline int meridiem(const std::wstring& text) {
    if (text == L"am" || text == L"a.m" || text == L"ص" || text == L"صباحا") return 1;
    if (text == L"pm" || text == L"p.m" || text == L"م" || text == L"مساء" || text == L"مساءا") return 2;
    return 0;
}
enum class Read { No, Yes, Invalid };
inline Read clock(const std::wstring& text, int half, int& h, int& m, int& s) {
    auto parts = split(text, L':');
    if (parts.size() > 3 || (parts.size() == 1 && !half)) return Read::No;
    h = m = s = 0;
    if (!digits(parts[0], h, 2)) return Read::No;
    if (parts.size() > 1 && (parts[1].size() != 2 || !digits(parts[1], m, 2))) return Read::No;
    if (parts.size() > 2 && (parts[2].size() != 2 || !digits(parts[2], s, 2))) return Read::No;
    if (m > 59 || s > 59 || h > 23 || (half && (h < 1 || h > 12))) return Read::Invalid;
    if (half) h = h % 12 + (half == 2 ? 12 : 0);
    return Read::Yes;
}
inline int month(const std::wstring& text) {
    static const wchar_t* names[] = {L"january", L"february", L"march", L"april", L"may", L"june", L"july", L"august", L"september", L"october", L"november", L"december"};
    static const wchar_t* arabic[] = {L"يناير", L"فبراير", L"مارس", L"ابريل",
        L"مايو", L"يونيو", L"يوليو", L"اغسطس",
        L"سبتمبر", L"اكتوبر", L"نوفمبر", L"ديسمبر"};
    for (int i = 0; i < 12; ++i) if (text == names[i] || text == std::wstring(names[i]).substr(0, 3) || text == arabic[i]) return i + 1;
    return 0;
}
inline bool valid(const civil::Date& d) {
    return d.year >= 1971 && d.year <= 2999 && d.month >= 1 && d.month <= 12 && d.day >= 1 && d.day <= civil::monthDays(d.year, d.month);
}
inline Read numericDate(const std::wstring& text, civil::Date& date) {
    for (wchar_t separator : {L'-', L'/'}) {
        auto parts = split(text, separator);
        int a, b, c;
        if (parts.size() != 3 || !digits(parts[0], a) || !digits(parts[1], b, 2) || !digits(parts[2], c)) continue;
        if (parts[0].size() == 4 && parts[2].size() <= 2) date = {a, b, c};
        else if (parts[0].size() > 2 || parts[2].size() != 4) continue;
        // Day and month order varies by country: accept only one possible reading.
        else if (a > 12 || a == b) date = {c, b, a};
        else if (b > 12) date = {c, a, b};
        else continue;
        return valid(date) ? Read::Yes : Read::Invalid;
    }
    return Read::No;
}
}
inline Suggestion parse(const std::wstring& input, const civil::Date& today, Options options = {}) {
    using namespace detail;
    Suggestion result;
    std::vector<Word> words;
    for (std::size_t i = 0; i < input.size();) {
        while (i < input.size() && std::iswspace(input[i])) ++i;
        std::size_t start = i;
        while (i < input.size() && !std::iswspace(input[i])) ++i;
        if (i > start) words.push_back({start, i, normalize(input.substr(start, i - start)), false});
    }
    auto word = [&](std::size_t i) { return i < words.size() ? words[i].text : std::wstring(); };
    auto take = [&](std::size_t first, std::size_t last, std::initializer_list<const wchar_t*> prefixes) {
        for (std::size_t i = first; i <= last; ++i) words[i].used = true;
        if (first && !words[first - 1].used)
            for (auto prefix : prefixes) if (words[first - 1].text == prefix) { words[first - 1].used = true; break; }
    };
    auto setDate = [&](const civil::Date& d) {
        if (result.hasDate && civil::gregorianDay(d) != civil::gregorianDay(result.date)) result.conflict = true;
        else { result.date = d; result.hasDate = true; }
    };
    const wchar_t* hour1 = L"الساعة";
    const wchar_t* hour2 = L"الساعه";
    const wchar_t* dayWord = L"يوم";
    const wchar_t* inWord = L"في";
    int current = civil::gregorianDay(today);
    for (std::size_t i = 0; i < words.size(); ++i) {
        if (words[i].used) continue;
        const std::wstring text = words[i].text;
        if (!options.ignoreImportant && (text == L"#important" || text == L"#مهم")) { result.important = true; words[i].used = true; continue; }
        if (options.ignoreWhen) continue;
        int relative = text == L"today" || text == L"اليوم" ? 0 :
            text == L"tomorrow" || text == L"غدا" || text == L"بكرة" || text == L"بكره" ? 1 : -1;
        if (relative >= 0) { setDate(civil::gregorianDate(current + relative)); take(i, i, {L"on", L"for", L"by"}); continue; }
        civil::Date date{};
        auto read = numericDate(text, date);
        if (read == Read::Invalid) result.invalid = true;
        if (read == Read::Yes) { setDate(date); take(i, i, {L"on", L"by", dayWord, inWord}); continue; }
        // "15 Dec", "Dec 15" and an optional year. Without one, use the next occurrence.
        int day = 0, named = 0;
        if ((digits(text, day, 2) && (named = month(word(i + 1)))) || ((named = month(text)) && digits(word(i + 1), day, 2))) {
            int year = 0;
            bool explicitYear = word(i + 2).size() == 4 && digits(word(i + 2), year);
            date = {explicitYear ? year : today.year, named, day};
            if (!explicitYear) for (int tries = 0; tries < 8 && (!valid(date) || civil::gregorianDay(date) < current); ++tries) ++date.year;
            if (valid(date)) { setDate(date); take(i, i + (explicitYear ? 2 : 1), {L"on", L"by", dayWord, inWord}); continue; }
            result.invalid = true;
        }
        int h = 0, m = 0, s = 0;
        std::size_t last = i;
        int half = meridiem(word(i + 1));
        read = half ? clock(text, half, h, m, s) : Read::No;
        if (read != Read::No) last = i + 1;
        else {
            half = 0;
            std::wstring clockText = text;
            for (std::size_t length : {std::size_t(3), std::size_t(2), std::size_t(1)}) {
                if (half || text.size() <= length) continue;
                wchar_t before = text[text.size() - length - 1];
                if (before < L'0' || before > L'9') continue;
                half = meridiem(text.substr(text.size() - length));
                if (half) clockText = text.substr(0, text.size() - length);
            }
            read = clock(clockText, half, h, m, s);
        }
        if (read == Read::Invalid) result.invalid = true;
        if (read == Read::Yes) {
            if (result.hasTime && (h != result.hour || m != result.minute || s != result.second)) result.conflict = true;
            else { result.hour = h; result.minute = m; result.second = s; result.hasTime = true; }
            take(i, last, {L"at", hour1, hour2});
        }
    }
    for (const auto& w : words) if (!w.used) {
        if (!result.title.empty()) result.title += L' ';
        result.title += input.substr(w.start, w.end - w.start);
    }
    return result;
}
} }
