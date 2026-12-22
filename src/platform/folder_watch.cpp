#include "folder_watch.h"
#include <algorithm>
#include <cwctype>

namespace dayapp {
namespace {
std::wstring lower(std::wstring s) { for (auto& c : s) c = static_cast<wchar_t>(std::towlower(c)); return s; }
bool endsWith(const std::wstring& s, const wchar_t* end) {
    std::wstring e(end);
    return s.size() >= e.size() && s.compare(s.size() - e.size(), e.size(), e) == 0;
}
// Still open for writing by the app that makes it, such as a browser.
bool busy(const std::wstring& path) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_SHARING_VIOLATION;
    CloseHandle(file);
    return false;
}
}
bool FolderWatch::partial(const std::wstring& name) {
    auto n = lower(name);
    if (n.empty() || n[0] == L'.' || n.compare(0, 2, L"~$") == 0) return true;
    for (auto end : {L".crdownload", L".part", L".partial", L".download", L".tmp", L".opdownload", L".!ut", L".aria2"})
        if (endsWith(n, end)) return true;
    return false;
}
bool FolderWatch::start(const std::wstring& folder, std::uint64_t now) {
    stop();
    folder_ = folder;
    change_ = FindFirstChangeNotificationW(folder.c_str(), FALSE, FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE);
    if (change_ == INVALID_HANDLE_VALUE) return false;
    list(now, true, nullptr);
    return true;
}
void FolderWatch::stop() {
    if (change_ != INVALID_HANDLE_VALUE) FindCloseChangeNotification(change_);
    change_ = INVALID_HANDLE_VALUE;
    files_.clear(); settling_ = false;
}
std::vector<FolderWatch::Arrival> FolderWatch::poll(std::uint64_t now) {
    std::vector<Arrival> found;
    if (change_ == INVALID_HANDLE_VALUE) return found;
    if (WaitForSingleObject(change_, 0) == WAIT_OBJECT_0) {
        settling_ = true;
        if (!FindNextChangeNotification(change_)) { stop(); return found; } // the folder went away
    }
    if (settling_) list(now, false, &found);
    return found;
}
void FolderWatch::list(std::uint64_t now, bool first, std::vector<Arrival>* found) {
    WIN32_FIND_DATAW data{};
    HANDLE search = FindFirstFileExW((folder_ + L"\\*").c_str(), FindExInfoBasic, &data, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    std::map<std::wstring, Seen> now_;
    std::vector<std::wstring> names;
    if (search != INVALID_HANDLE_VALUE) {
        do {
            if (data.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) continue;
            std::wstring name = data.cFileName, key = lower(name);
            Seen seen; seen.size = static_cast<std::uint64_t>(data.nFileSizeHigh) << 32 | data.nFileSizeLow; seen.written = data.ftLastWriteTime;
            auto before = files_.find(key);
            if (first) { seen.reported = true; }
            else if (before == files_.end()) { seen.since = now; }
            else {
                seen.reported = before->second.reported;
                bool same = before->second.size == seen.size && CompareFileTime(&before->second.written, &seen.written) == 0;
                seen.since = same ? before->second.since : now;
            }
            now_[key] = seen;
            names.push_back(name);
        } while (FindNextFileW(search, &data));
        FindClose(search);
    }
    files_.swap(now_);
    if (first || !found) return;
    bool waiting = false;
    for (const auto& name : names) {
        auto& seen = files_[lower(name)];
        if (seen.reported || partial(name)) continue;
        // A browser may keep "name.part" beside the finished name until it is done.
        if (files_.count(lower(name) + L".part") || files_.count(lower(name) + L".crdownload")) { waiting = true; continue; }
        std::wstring path = folder_ + L"\\" + name;
        if (now - seen.since < settle || busy(path)) { waiting = true; continue; }
        seen.reported = true;
        Arrival a; a.path = path; a.name = name; a.size = seen.size;
        found->push_back(a);
    }
    settling_ = waiting;
}
}
