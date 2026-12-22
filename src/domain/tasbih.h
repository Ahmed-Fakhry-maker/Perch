#pragma once
#include <sstream>
#include <string>
#include <vector>

namespace dayapp {
struct Dhikr {
    std::wstring name, text; // a reading in Latin letters, and the Arabic
    int target = 33;         // 0 counts without a target
};
// Short, widely known phrases only. People add their own, of any length, in adhkar.txt.
inline const std::vector<Dhikr>& builtInAdhkar() {
    static const std::vector<Dhikr> list = {
        {L"SubhanAllah", L"\u0633\u0628\u062D\u0627\u0646 \u0627\u0644\u0644\u0647", 33},
        {L"Alhamdulillah", L"\u0627\u0644\u062D\u0645\u062F \u0644\u0644\u0647", 33},
        {L"Allahu Akbar", L"\u0627\u0644\u0644\u0647 \u0623\u0643\u0628\u0631", 34},
        {L"La ilaha illa Allah", L"\u0644\u0627 \u0625\u0644\u0647 \u0625\u0644\u0627 \u0627\u0644\u0644\u0647", 100},
        {L"Astaghfirullah", L"\u0623\u0633\u062A\u063A\u0641\u0631 \u0627\u0644\u0644\u0647", 100},
        {L"SubhanAllahi wa bihamdihi", L"\u0633\u0628\u062D\u0627\u0646 \u0627\u0644\u0644\u0647 \u0648\u0628\u062D\u0645\u062F\u0647", 100},
        {L"La hawla wa la quwwata illa billah", L"\u0644\u0627 \u062D\u0648\u0644 \u0648\u0644\u0627 \u0642\u0648\u0629 \u0625\u0644\u0627 \u0628\u0627\u0644\u0644\u0647", 100},
        {L"Salawat", L"\u0627\u0644\u0644\u0647\u0645 \u0635\u0644 \u0639\u0644\u0649 \u0645\u062D\u0645\u062F", 100},
    };
    return list;
}
// adhkar.txt: one dhikr a line, optionally ending in "| 33" for its target. Lines starting with # are notes.
inline std::vector<Dhikr> parseAdhkar(const std::wstring& text) {
    std::vector<Dhikr> result; std::wstring line;
    auto trim = [](std::wstring value) {
        auto first = value.find_first_not_of(L" \t\r\uFEFF"), last = value.find_last_not_of(L" \t\r");
        return first == std::wstring::npos ? std::wstring() : value.substr(first, last - first + 1);
    };
    for (wchar_t c : text + L"\n") {
        if (c != L'\n') { line += c; continue; }
        auto value = trim(line); line.clear();
        if (value.empty() || value[0] == L'#') continue;
        Dhikr dhikr; dhikr.target = 0;
        auto bar = value.rfind(L'|');
        if (bar != std::wstring::npos) {
            auto count = trim(value.substr(bar + 1)); int target = 0; bool digits = !count.empty() && count.size() <= 5;
            for (wchar_t d : count) { if (d < L'0' || d > L'9') { digits = false; break; } target = target * 10 + (d - L'0'); }
            if (digits) { dhikr.target = target; value = trim(value.substr(0, bar)); }
        }
        if (value.empty()) continue;
        if (value.size() > 400) value.resize(400);
        dhikr.text = value; dhikr.name = value.size() > 40 ? value.substr(0, 38) + L"\u2026" : value;
        result.push_back(dhikr);
        if (result.size() == 200) break;
    }
    return result;
}
// A counter like a string of beads. The after-prayer tasbih counts 33 SubhanAllah, 33 Alhamdulillah
// and 34 Allahu Akbar in turn; any other dhikr counts to its target and starts again.
class Tasbih {
public:
    static constexpr int afterPrayer = -1;
    enum class Event { Counted, Reached, NextPhrase, Finished };
    int phrase() const { return phrase_; }
    int count() const { return count_; }
    int step() const { return step_; }
    int rounds() const { return rounds_; }
    int total(int today) const { return day_ == today ? total_ : 0; }
    // The dhikr being counted now: in the after-prayer tasbih, the first three built-in phrases.
    int current() const { return phrase_ == afterPrayer ? step_ : phrase_; }
    int goal(int chosenTarget) const { return phrase_ == afterPrayer ? (step_ == 2 ? 34 : 33) : chosenTarget; }
    bool reached(int chosenTarget) const { int g = goal(chosenTarget); return done_ || (g > 0 && count_ >= g); }
    void choose(int phrase) { phrase_ = phrase < afterPrayer ? afterPrayer : phrase; reset(); rounds_ = 0; }
    void reset() { count_ = 0; step_ = 0; done_ = false; }
    Event press(int today, int chosenTarget) {
        newDay(today);
        if (done_) { done_ = false; count_ = 0; step_ = 0; }
        ++count_; ++total_;
        int g = goal(chosenTarget);
        if (g <= 0 || count_ < g) return Event::Counted;
        if (phrase_ == afterPrayer && step_ < 2) { ++step_; count_ = 0; return Event::NextPhrase; }
        done_ = true; ++rounds_;
        return phrase_ == afterPrayer ? Event::Finished : Event::Reached;
    }
    void undo(int today, int chosenTarget) {
        newDay(today);
        if (done_) { done_ = false; if (rounds_) --rounds_; }
        if (count_ > 0) --count_;
        else if (phrase_ == afterPrayer && step_ > 0) { --step_; count_ = goal(chosenTarget) - 1; }
        else return;
        if (total_) --total_;
    }
    std::wstring save() const {
        std::wostringstream out;
        out << phrase_ << L' ' << count_ << L' ' << step_ << L' ' << rounds_ << L' ' << total_ << L' ' << day_ << L' ' << (done_ ? 1 : 0);
        return out.str();
    }
    static Tasbih load(const std::wstring& text, int phrases) {
        Tasbih t; std::wistringstream in(text); int done = 0;
        if (!(in >> t.phrase_ >> t.count_ >> t.step_ >> t.rounds_ >> t.total_ >> t.day_ >> done) ||
            t.phrase_ < afterPrayer || t.phrase_ >= phrases || t.count_ < 0 || t.count_ > 1000000 || t.step_ < 0 || t.step_ > 2 ||
            (t.phrase_ != afterPrayer && t.step_) || t.rounds_ < 0 || t.total_ < 0) return Tasbih();
        t.done_ = done != 0;
        return t;
    }
private:
    int phrase_ = afterPrayer, count_ = 0, step_ = 0, rounds_ = 0, total_ = 0, day_ = 0;
    bool done_ = false;
    void newDay(int today) { if (day_ != today) { day_ = today; total_ = 0; } }
};
}
