#pragma once
#include <algorithm>
#include <cstdint>
#include <cwctype>
#include <string>
#include <utility>
#include <vector>

namespace dayapp {
// Text copied recently, newest first. It lives in memory only and is gone when Perch closes.
struct Clip { std::wstring text; std::uint64_t at = 0; bool pinned = false; };
class ClipHistory {
    std::vector<Clip> items_;
    void trim() {
        std::size_t loose = 0;
        for (const auto& c : items_) if (!c.pinned) ++loose;
        for (auto i = items_.size(); i-- > 0 && loose > limit;) if (!items_[i].pinned) { items_.erase(items_.begin() + i); --loose; }
    }
public:
    static constexpr std::size_t limit = 30;       // entries kept besides pinned ones
    static constexpr std::size_t longest = 20000;  // characters; longer copies are not kept
    const std::vector<Clip>& items() const { return items_; }
    // Returns false for text that is not kept: empty, only spaces, or too long.
    // By value: text may be an entry of this history, which is erased below.
    bool add(std::wstring text, std::uint64_t now) {
        if (text.empty() || text.size() > longest || text.find_first_not_of(L" \t\r\n") == std::wstring::npos) return false;
        bool pinned = false;
        for (auto i = items_.begin(); i != items_.end(); ++i) if (i->text == text) { pinned = i->pinned; items_.erase(i); break; }
        Clip clip; clip.text = std::move(text); clip.at = now; clip.pinned = pinned;
        items_.insert(items_.begin(), clip);
        trim();
        return true;
    }
    void pin(std::size_t index, bool on) { if (index < items_.size()) { items_[index].pinned = on; trim(); } }
    void remove(std::size_t index) { if (index < items_.size()) items_.erase(items_.begin() + index); }
    void clear() { items_.erase(std::remove_if(items_.begin(), items_.end(), [](const Clip& c) { return !c.pinned; }), items_.end()); }
    void forget() { items_.clear(); items_.shrink_to_fit(); }
    // Indexes of entries containing every word of query, ignoring case.
    std::vector<std::size_t> matching(const std::wstring& query) const {
        auto lower = [](std::wstring s) { for (auto& c : s) c = static_cast<wchar_t>(std::towlower(c)); return s; };
        std::vector<std::wstring> words;
        std::wstring word;
        for (wchar_t c : lower(query) + L" ") {
            if (std::iswspace(c)) { if (!word.empty()) words.push_back(word); word.clear(); } else word += c;
        }
        std::vector<std::size_t> found;
        for (std::size_t i = 0; i < items_.size(); ++i) {
            auto text = lower(items_[i].text);
            bool all = true;
            for (const auto& w : words) if (text.find(w) == std::wstring::npos) { all = false; break; }
            if (all) found.push_back(i);
        }
        return found;
    }
};
// One line for a list: runs of spaces and line breaks become one space, cut to length with an ellipsis.
inline std::wstring clipPreview(const std::wstring& text, std::size_t length = 90) {
    std::wstring line;
    bool space = false;
    for (wchar_t c : text) {
        if (c == L' ' || c == L'\t' || c == L'\r' || c == L'\n') { space = !line.empty(); continue; }
        if (space) { line += L' '; space = false; }
        line += c;
        if (line.size() > length) { line.resize(length - 1); line += L'\u2026'; break; }
    }
    return line;
}
// How long ago, in words: "Just now", "5 min ago", "2 h ago". Times are milliseconds.
inline std::wstring clipAge(std::uint64_t at, std::uint64_t now) {
    std::uint64_t minutes = now > at ? (now - at) / 60000 : 0;
    if (minutes < 1) return L"Just now";
    if (minutes < 60) return std::to_wstring(minutes) + L" min ago";
    return std::to_wstring(minutes / 60) + L" h ago";
}
}
