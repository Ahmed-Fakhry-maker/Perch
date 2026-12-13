#pragma once
#include "../domain/quick_capture.h"
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace dayapp {
// One thing Perch can do. The same list fills the tiles and answers the search in the notch,
// so a new feature becomes reachable by adding one entry.
struct NotchFeature {
    int id;
    int icon;
    std::wstring name;
    std::wstring words;  // other words people may type, in English and Arabic
    std::wstring state;  // shown at the end of the row, such as On or the current choice
    std::wstring tile;   // short label; features with one are shown before anything is typed
    bool stays = false;  // the notch remains open
};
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
