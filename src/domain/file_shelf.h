#pragma once
#include <algorithm>
#include <cwctype>
#include <string>
#include <vector>

namespace dayapp {
// Files dropped on the notch, kept close for later. The shelf holds their paths, never copies,
// so a file stays where it is and the shelf only remembers it. The newest file comes first.
class FileShelf {
    std::vector<std::wstring> items_;
    static std::wstring folded(const std::wstring& path) {
        std::wstring value = path;
        for (auto& c : value) c = c == L'/' ? L'\\' : static_cast<wchar_t>(std::towlower(c));
        while (value.size() > 3 && value.back() == L'\\') value.pop_back();
        return value;
    }
    std::size_t find(const std::wstring& path) const {
        auto wanted = folded(path);
        for (std::size_t i = 0; i < items_.size(); ++i) if (folded(items_[i]) == wanted) return i;
        return items_.size();
    }
public:
    enum : std::size_t { capacity = 40 };
    // A full path such as C:\Folder\File.txt or \\server\share\File.txt.
    static bool usable(const std::wstring& path) {
        if (path.size() < 3 || path.size() > 32767 || path.find_first_of(L"\r\n") != std::wstring::npos) return false;
        bool drive = std::iswalpha(path[0]) && path[1] == L':' && (path[2] == L'\\' || path[2] == L'/');
        bool share = path[0] == L'\\' && path[1] == L'\\';
        return drive || share;
    }
    // Returns how many paths are new. A file already on the shelf moves to the front.
    int add(const std::vector<std::wstring>& paths) {
        int added = 0;
        for (auto it = paths.rbegin(); it != paths.rend(); ++it) {
            if (!usable(*it)) continue;
            auto at = find(*it);
            if (at < items_.size()) items_.erase(items_.begin() + static_cast<std::ptrdiff_t>(at)); else ++added;
            items_.insert(items_.begin(), *it);
        }
        if (items_.size() > capacity) items_.resize(capacity);
        return added;
    }
    bool remove(const std::wstring& path) {
        auto at = find(path);
        if (at == items_.size()) return false;
        items_.erase(items_.begin() + static_cast<std::ptrdiff_t>(at));
        return true;
    }
    // Keeps only the files for which exists() is true. Returns how many left.
    template<class Exists> int prune(Exists exists) {
        auto before = items_.size();
        items_.erase(std::remove_if(items_.begin(), items_.end(), [&](const std::wstring& path) { return !exists(path); }), items_.end());
        return static_cast<int>(before - items_.size());
    }
    void clear() { items_.clear(); }
    bool empty() const { return items_.empty(); }
    std::size_t size() const { return items_.size(); }
    const std::vector<std::wstring>& items() const { return items_; }
    // One path per line. Lines that are not full paths are skipped.
    std::wstring save() const {
        std::wstring text;
        for (const auto& path : items_) text += path + L"\n";
        return text;
    }
    static FileShelf load(const std::wstring& text) {
        std::vector<std::wstring> lines; std::wstring line;
        for (wchar_t c : text + L"\n") {
            if (c == L'\n') { if (!line.empty() && line.back() == L'\r') line.pop_back(); if (!line.empty()) lines.push_back(line); line.clear(); }
            else if (c != 0xFEFF) line += c;
        }
        FileShelf shelf; shelf.add(lines);
        return shelf;
    }
    static std::wstring name(const std::wstring& path) {
        auto cut = path.find_last_of(L"\\/");
        return cut == std::wstring::npos || cut + 1 >= path.size() ? path : path.substr(cut + 1);
    }
    static std::wstring folder(const std::wstring& path) {
        auto cut = path.find_last_of(L"\\/");
        if (cut == std::wstring::npos) return {};
        return path.substr(0, cut == 2 && path[1] == L':' ? 3 : cut);
    }
};
}
