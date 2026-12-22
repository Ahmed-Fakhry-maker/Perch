#pragma once
#include "windows_util.h"
#include <cstdint>
#include <map>
#include <vector>

namespace dayapp {
// Notices files that finish arriving in a folder, such as downloads. Poll it about once a second:
// it lists the folder only after Windows says something changed there. Files that were there when
// it started are never reported.
class FolderWatch {
public:
    struct Arrival { std::wstring path, name; std::uint64_t size = 0; };
    static constexpr std::uint64_t settle = 2000; // unchanged this long, and no longer being written
    FolderWatch() = default;
    ~FolderWatch() { stop(); }
    FolderWatch(const FolderWatch&) = delete;
    FolderWatch& operator=(const FolderWatch&) = delete;
    bool start(const std::wstring& folder, std::uint64_t now);
    void stop();
    bool watching() const { return change_ != INVALID_HANDLE_VALUE; }
    const std::wstring& folder() const { return folder_; }
    std::vector<Arrival> poll(std::uint64_t now);
    // A download still in progress, judged by its name, such as "report.pdf.crdownload".
    static bool partial(const std::wstring& name);
private:
    struct Seen { std::uint64_t size = 0; FILETIME written{}; std::uint64_t since = 0; bool reported = false; };
    std::wstring folder_;
    HANDLE change_ = INVALID_HANDLE_VALUE;
    std::map<std::wstring, Seen> files_; // by name in lower case
    bool settling_ = false;              // a change is not finished yet
    void list(std::uint64_t now, bool first, std::vector<Arrival>* found);
};
}
