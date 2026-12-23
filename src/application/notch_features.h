#pragma once
#include "../domain/quick_capture.h"
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace dayapp {
// The notch's sections. Each feature has one place, so there is one way to find it by looking.
enum class NotchCategory { Tasks, Day, Prayer, Files, Pc, Settings };
constexpr int notchCategories = 6;
// One thing Perch can do. The same list fills the tiles and the tabs of each category and answers the
// search in the notch, so a new feature becomes reachable by adding one entry.
struct NotchFeature {
    int id = 0;
    int icon = 0;
    NotchCategory category = NotchCategory::Tasks;
    std::wstring name;
    std::wstring words;  // other words people may type, in English and Arabic
    std::wstring state;  // On, the current choice, or what it shows now
    int order = 0;       // the place of its tile in the category, from 1; 0 is found by searching only
    std::wstring label;  // the short name on the tile and the tab
    bool tab = false;    // opens a tool, which has a tab beside the category's other tools
    bool active = false; // something is running or on, so its state stands out
    NotchFeature& tile(int place, const wchar_t* text, bool tool = false, bool lit = false) { order = place; label = text; tab = tool; active = lit; return *this; }
};
// The tiles of a category in their order, or only the tools that have tabs.
inline std::vector<NotchFeature> categoryFeatures(const std::vector<NotchFeature>& features, NotchCategory category, bool tabsOnly = false) {
    std::vector<NotchFeature> result;
    for (const auto& feature : features) if (feature.category == category && feature.order && (feature.tab || !tabsOnly)) result.push_back(feature);
    std::stable_sort(result.begin(), result.end(), [](const NotchFeature& a, const NotchFeature& b) { return a.order < b.order; });
    return result;
}
// Every typed word must start a word of the name or its other words. Name matches come first.
inline std::vector<NotchFeature> matchFeatures(const std::vector<NotchFeature>& features, const std::wstring& text, std::size_t limit) {
    auto split = [](const std::wstring& value) {
        std::vector<std::wstring> words; std::wstring word;
        for (wchar_t c : capture::detail::normalize(value) + L" ") {
            if (std::iswspace(c)) { if (!word.empty()) words.push_back(word); word.clear(); }
            else word += c;
        }
        return words;
    };
    auto typed = split(text);
    std::vector<std::pair<int, const NotchFeature*>> found;
    for (const auto& feature : features) {
        auto name = split(feature.name), other = split(feature.words);
        int score = 0;
        for (std::size_t i = 0; i < typed.size() && score < 1000; ++i) {
            auto starts = [&](const std::wstring& word) { return word.compare(0, typed[i].size(), typed[i]) == 0; };
            auto best = [&](const std::vector<std::wstring>& words) { // a complete word beats the start of a longer one
                return std::find(words.begin(), words.end(), typed[i]) != words.end() ? 0 : std::any_of(words.begin(), words.end(), starts) ? 1 : 1000;
            };
            int inName = best(name), place = i == 0 && !name.empty() && starts(name.front()) ? 0 : 2;
            score += inName < 1000 ? inName + place : best(other) + 6;
        }
        if (score < 1000 && !typed.empty()) found.push_back({score, &feature});
    }
    std::stable_sort(found.begin(), found.end(), [](const std::pair<int, const NotchFeature*>& a, const std::pair<int, const NotchFeature*>& b) { return a.first < b.first; });
    std::vector<NotchFeature> result;
    for (const auto& item : found) if (result.size() < limit) result.push_back(*item.second);
    return result;
}
}
