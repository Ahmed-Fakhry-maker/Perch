#pragma once
#include <algorithm>
#include <cstdint>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace dayapp {
// A countdown keeps the moment it ends, in UTC milliseconds, so it survives closing Perch.
struct Countdown {
    int id = 0;
    std::wstring name;
    std::int64_t duration = 0; // milliseconds
    std::int64_t ends = 0;     // while running
    std::int64_t left = 0;     // while paused
    bool paused = false;
    std::int64_t remaining(std::int64_t now) const { return paused ? left : std::max<std::int64_t>(0, ends - now); }
    double progress(std::int64_t now) const { return duration > 0 ? std::min(1.0, 1.0 - remaining(now) / static_cast<double>(duration)) : 0; }
};
class Countdowns {
    std::vector<Countdown> list_;
    int next_ = 1;
    Countdown* find(int id) { for (auto& c : list_) if (c.id == id) return &c; return nullptr; }
public:
    static constexpr std::size_t limit = 8;
    static constexpr std::int64_t longest = 24LL * 3600 * 1000;
    const std::vector<Countdown>& all() const { return list_; }
    bool empty() const { return list_.empty(); }
    int add(std::wstring name, std::int64_t duration, std::int64_t now) {
        if (list_.size() >= limit) throw std::runtime_error("Eight timers are running. Stop one first.");
        if (duration < 1000 || duration > longest) throw std::runtime_error("Choose between 1 second and 24 hours.");
        auto first = name.find_first_not_of(L" \t"), last = name.find_last_not_of(L" \t");
        name = first == std::wstring::npos ? L"" : name.substr(first, last - first + 1);
        for (auto& c : name) if (c == L'\t' || c == L'\r' || c == L'\n' || c == L'|') c = L' ';
        if (name.size() > 40) name.resize(40);
        Countdown c; c.id = next_++; c.name = name.empty() ? L"Timer" : name; c.duration = duration; c.ends = now + duration;
        list_.push_back(c);
        return c.id;
    }
    void pause(int id, std::int64_t now) { if (auto c = find(id)) if (!c->paused) { c->left = c->remaining(now); c->paused = true; } }
    void resume(int id, std::int64_t now) { if (auto c = find(id)) if (c->paused) { c->ends = now + c->left; c->paused = false; } }
    void extend(int id, std::int64_t by, std::int64_t now) {
        if (auto c = find(id)) {
            auto total = std::min(longest, c->remaining(now) + by);
            if (c->paused) c->left = total; else c->ends = now + total;
            c->duration = std::max(c->duration, total);
        }
    }
    void remove(int id) { list_.erase(std::remove_if(list_.begin(), list_.end(), [&](const Countdown& c) { return c.id == id; }), list_.end()); }
    // Takes out the timers that have ended.
    std::vector<Countdown> finished(std::int64_t now) {
        std::vector<Countdown> done;
        for (const auto& c : list_) if (!c.paused && c.ends <= now) done.push_back(c);
        list_.erase(std::remove_if(list_.begin(), list_.end(), [&](const Countdown& c) { return !c.paused && c.ends <= now; }), list_.end());
        return done;
    }
    // The one to show in the notch: the running timer that ends first, otherwise a paused one.
    const Countdown* soonest(std::int64_t now) const {
        const Countdown* best = nullptr;
        for (const auto& c : list_) {
            if (!best || (best->paused && !c.paused) || (best->paused == c.paused && c.remaining(now) < best->remaining(now))) best = &c;
        }
        return best;
    }
    std::wstring save() const {
        std::wostringstream out;
        for (const auto& c : list_) out << c.duration << L' ' << c.ends << L' ' << c.left << L' ' << (c.paused ? 1 : 0) << L' ' << c.name << L'|';
        return out.str();
    }
    static Countdowns load(const std::wstring& text) {
        Countdowns result; std::wstring item;
        for (wchar_t ch : text) {
            if (ch != L'|') { item += ch; continue; }
            std::wistringstream in(item); Countdown c; int paused = 0;
            if (in >> c.duration >> c.ends >> c.left >> paused && c.duration >= 1000 && c.duration <= longest && c.left >= 0 && c.left <= longest &&
                result.list_.size() < limit) {
                std::getline(in, c.name);
                if (!c.name.empty() && c.name[0] == L' ') c.name.erase(0, 1);
                c.paused = paused != 0; c.id = result.next_++;
                if (c.name.empty()) c.name = L"Timer";
                result.list_.push_back(c);
            }
            item.clear();
        }
        return result;
    }
};
// 4:05, or 1:02:03 from an hour. Rounded up, so a timer shows 0:01 until it ends.
inline std::wstring countdownText(std::int64_t milliseconds) {
    auto seconds = std::max<std::int64_t>(0, (milliseconds + 999) / 1000);
    auto two = [](std::int64_t value) { return (value < 10 ? L"0" : L"") + std::to_wstring(value); };
    if (seconds >= 3600) return std::to_wstring(seconds / 3600) + L":" + two(seconds / 60 % 60) + L":" + two(seconds % 60);
    return std::to_wstring(seconds / 60) + L":" + two(seconds % 60);
}
// A name for a timer nobody named: "5 min", "2 hours", or its clock text.
inline std::wstring durationName(std::int64_t milliseconds) {
    if (milliseconds >= 3600000 && milliseconds % 3600000 == 0) return std::to_wstring(milliseconds / 3600000) + (milliseconds == 3600000 ? L" hour" : L" hours");
    if (milliseconds % 60000 == 0) return std::to_wstring(milliseconds / 60000) + L" min";
    return countdownText(milliseconds);
}
// What people type for a timer: "5" or "2.5" minutes, "90s", "1h", "1h30", "1:30" (minutes and seconds)
// or "1:00:00". Zero when it cannot be read.
inline std::int64_t parseDuration(const std::wstring& typed) {
    std::wstring text;
    for (wchar_t c : typed) if (c != L' ') text += static_cast<wchar_t>(c >= L'A' && c <= L'Z' ? c - L'A' + L'a' : c);
    if (text.empty()) return 0;
    auto digits = [](const std::wstring& part, double& value) {
        if (part.empty() || part.size() > 8) return false;
        int dots = 0; for (wchar_t c : part) { if (c == L'.') ++dots; else if (c < L'0' || c > L'9') return false; }
        if (dots > 1 || part == L".") return false;
        value = std::stod(part); return true;
    };
    double total = 0, value = 0;
    if (text.find(L':') != std::wstring::npos) {
        std::vector<std::wstring> parts; std::wstring part;
        for (wchar_t c : text + L":") { if (c == L':') { parts.push_back(part); part.clear(); } else part += c; }
        if (parts.size() > 3) return 0;
        // m:s or h:m:s, each part sixty of the next
        for (auto& p : parts) { if (!digits(p, value) || p.find(L'.') != std::wstring::npos) return 0; total = total * 60 + value; }
        return static_cast<std::int64_t>(total * 1000);
    }
    auto h = text.find(L'h');
    if (h != std::wstring::npos) {
        if (!digits(text.substr(0, h), value)) return 0;
        total = value * 3600;
        auto rest = text.substr(h + 1);
        if (!rest.empty() && rest.back() == L'm') rest.pop_back();
        if (!rest.empty()) { if (!digits(rest, value)) return 0; total += value * 60; }
        return static_cast<std::int64_t>(total * 1000);
    }
    double unit = 60;
    if (text.back() == L's') { unit = 1; text.pop_back(); }
    else if (text.back() == L'm') text.pop_back();
    if (!digits(text, value)) return 0;
    return static_cast<std::int64_t>(value * unit * 1000);
}
// One line for a new timer: "5", "Tea 5", "Laundry 1h30" or "90s eggs". The name may be missing; zero when no time is found.
struct TimerEntry { std::wstring name; std::int64_t milliseconds = 0; };
inline TimerEntry parseTimer(const std::wstring& typed) {
    std::vector<std::wstring> words; std::wstring word;
    for (wchar_t c : typed + L" ") { if (c != L' ' && c != L'\t') word += c; else if (!word.empty()) { words.push_back(word); word.clear(); } }
    auto unit = [](std::wstring text) { // "min", "hour" and the like, as the letter parseDuration reads
        for (auto& c : text) if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
        for (auto name : {L"m", L"min", L"mins", L"minute", L"minutes"}) if (text == name) return L"m";
        for (auto name : {L"h", L"hour", L"hours", L"hr"}) if (text == name) return L"h";
        for (auto name : {L"s", L"sec", L"secs", L"second", L"seconds"}) if (text == name) return L"s";
        return L"";
    };
    auto join = [&](std::size_t from, std::size_t to) { std::wstring text; for (; from < to; ++from) text += (text.empty() ? L"" : L" ") + words[from]; return text; };
    if (words.empty()) return {};
    std::size_t last = words.size() - 1;
    if (last && *unit(words[last])) { // "Tea 5 min"
        if (auto time = parseDuration(words[last - 1] + unit(words[last]))) return {join(0, last - 1), time};
        return {};
    }
    if (last) { auto hours = words[last - 1]; if (hours.back() == L'h' || hours.back() == L'H') if (auto time = parseDuration(hours + words[last])) return {join(0, last - 1), time}; } // "1h 30"
    if (auto time = parseDuration(words[last])) return {join(0, last), time};
    if (auto time = parseDuration(words[0])) return {join(1, words.size()), time};
    return {};
}
// "Time for water" every so often, within the hours chosen, counting today's glasses.
class WaterReminder {
public:
    bool on = false;
    int every = 60, from = 9 * 60, until = 21 * 60, goal = 8; // minutes; local minutes of the day; glasses
    int glasses = 0, day = 0;
    std::int64_t next = 0; // UTC seconds
    int today(int civilDay) { if (day != civilDay) { day = civilDay; glasses = 0; } return glasses; }
    int count(int civilDay) const { return day == civilDay ? glasses : 0; }
    bool within(int localMinutes) const { return from <= until ? localMinutes >= from && localMinutes < until : localMinutes >= from || localMinutes < until; }
    // Due once the time has come, inside the hours. Outside them the reminder waits for the next start.
    bool due(std::int64_t now, int localMinutes) const { return on && next && now >= next && within(localMinutes); }
    void start(std::int64_t now) { next = now + every * 60; }
    void drank(std::int64_t now, int civilDay) { today(civilDay); ++glasses; next = now + every * 60; }
    void later(std::int64_t now) { next = now + 15 * 60; }
    std::wstring save() const {
        std::wostringstream out;
        out << (on ? 1 : 0) << L' ' << every << L' ' << from << L' ' << until << L' ' << goal << L' ' << glasses << L' ' << day << L' ' << next;
        return out.str();
    }
    static WaterReminder load(const std::wstring& text) {
        WaterReminder w; std::wistringstream in(text); int on = 0;
        WaterReminder parsed;
        if (in >> on >> parsed.every >> parsed.from >> parsed.until >> parsed.goal >> parsed.glasses >> parsed.day >> parsed.next &&
            parsed.every >= 15 && parsed.every <= 240 && parsed.from >= 0 && parsed.from < 1440 && parsed.until >= 0 && parsed.until < 1440 &&
            parsed.goal >= 1 && parsed.goal <= 20 && parsed.glasses >= 0 && parsed.glasses <= 99) {
            parsed.on = on != 0; return parsed;
        }
        return w;
    }
};
}
