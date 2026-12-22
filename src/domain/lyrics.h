#pragma once
#include <algorithm>
#include <cstdint>
#include <cwctype>
#include <string>
#include <vector>

namespace dayapp {
struct LyricLine { std::int64_t ms = -1; std::wstring text; }; // ms is -1 for lyrics without times
// Timed lyrics in the LRC format: "[01:02.50]words". A line may carry several times, and an
// [offset:+250] tag shows them all 250 ms sooner. Other tags are left out. The result is in time order.
inline std::vector<LyricLine> parseLrc(const std::wstring& lrc) {
    std::vector<LyricLine> lines;
    std::int64_t offset = 0;
    std::size_t start = 0;
    while (start <= lrc.size()) {
        std::size_t end = lrc.find(L'\n', start);
        std::wstring line = lrc.substr(start, end == std::wstring::npos ? std::wstring::npos : end - start);
        start = end == std::wstring::npos ? lrc.size() + 1 : end + 1;
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        std::vector<std::int64_t> times;
        std::size_t at = 0;
        while (at < line.size() && line[at] == L'[') {
            std::size_t close = line.find(L']', at);
            if (close == std::wstring::npos) break;
            std::wstring tag = line.substr(at + 1, close - at - 1);
            at = close + 1;
            if (tag.compare(0, 7, L"offset:") == 0) { try { offset = std::stoll(tag.substr(7)); } catch (...) {} continue; }
            int minutes = 0; double seconds = -1; wchar_t extra = 0;
            if (swscanf_s(tag.c_str(), L"%d:%lf%c", &minutes, &seconds, &extra, 1) == 2 && minutes >= 0 && seconds >= 0 && seconds < 60)
                times.push_back(static_cast<std::int64_t>(minutes) * 60000 + static_cast<std::int64_t>(seconds * 1000 + .5));
        }
        std::wstring text = line.substr(at);
        while (!text.empty() && std::iswspace(text.front())) text.erase(text.begin());
        while (!text.empty() && std::iswspace(text.back())) text.pop_back();
        for (auto t : times) { LyricLine l; l.ms = t; l.text = text; lines.push_back(l); }
    }
    for (auto& l : lines) l.ms = std::max<std::int64_t>(0, l.ms - offset);
    std::stable_sort(lines.begin(), lines.end(), [](const LyricLine& a, const LyricLine& b) { return a.ms < b.ms; });
    return lines;
}
// Untimed lyrics, one line each, for showing in full.
inline std::vector<LyricLine> plainLines(const std::wstring& text) {
    std::vector<LyricLine> lines;
    std::size_t start = 0;
    while (start < text.size()) {
        std::size_t end = text.find(L'\n', start);
        std::wstring line = text.substr(start, end == std::wstring::npos ? std::wstring::npos : end - start);
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        LyricLine l; l.text = line; lines.push_back(l);
        if (end == std::wstring::npos) break;
        start = end + 1;
    }
    return lines;
}
// The words to search for when an app names a song like a video: "Singer - Song (Official Video) [4K]".
inline std::wstring searchWords(const std::wstring& title) {
    std::wstring kept;
    int depth = 0;
    for (wchar_t c : title) {
        if (c == L'(' || c == L'[' || c == L'{' || c == 0x3010) { ++depth; continue; }
        if (c == L')' || c == L']' || c == L'}' || c == 0x3011) { if (depth) --depth; continue; }
        if (!depth) kept += c;
    }
    for (const wchar_t* tail : {L" | ", L" // "}) { auto at = kept.find(tail); if (at != std::wstring::npos) kept.erase(at); } // the uploader, not the song
    std::wstring words;
    bool space = false;
    for (wchar_t c : kept) {
        if (std::iswspace(c) || c == L'"') { space = !words.empty(); continue; }
        if (space) words += L' ';
        space = false;
        words += c;
    }
    return words;
}
// The line being sung at ms, or -1 before the first or for untimed lyrics.
inline int lyricAt(const std::vector<LyricLine>& lines, std::int64_t ms) {
    if (lines.empty() || lines.front().ms < 0) return -1;
    auto after = std::upper_bound(lines.begin(), lines.end(), ms, [](std::int64_t t, const LyricLine& l) { return t < l.ms; });
    return static_cast<int>(after - lines.begin()) - 1;
}
}
