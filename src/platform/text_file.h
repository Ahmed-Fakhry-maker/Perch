#pragma once
#include "windows_util.h"
#include <cstdio>
#include <vector>

namespace dayapp {
// Small UTF-8 files in the data folder. A missing file reads as empty. Writing goes through a
// temporary file, so a crash or a full disk leaves the previous copy whole.
inline std::wstring readTextFile(const std::wstring& path, std::size_t limit = 4 * 1024 * 1024) {
    FILE* stream = _wfopen(path.c_str(), L"rb");
    if (!stream) return {};
    std::string bytes; char buffer[16384];
    for (std::size_t got; (got = std::fread(buffer, 1, sizeof(buffer), stream)) > 0;) {
        bytes.append(buffer, got);
        if (bytes.size() > limit) { std::fclose(stream); throw std::runtime_error("A file in the data folder is too large to read."); }
    }
    std::fclose(stream);
    if (bytes.size() >= 3 && bytes.compare(0, 3, "\xEF\xBB\xBF") == 0) bytes.erase(0, 3);
    return fromUtf8(bytes);
}
inline void writeTextFile(const std::wstring& path, const std::wstring& text) {
    auto bytes = toUtf8(text);
    auto temporary = path + L".tmp";
    FILE* stream = _wfopen(temporary.c_str(), L"wb");
    if (!stream) throw std::runtime_error("Could not save. Check that your data folder is writable.");
    bool written = std::fwrite(bytes.data(), 1, bytes.size(), stream) == bytes.size();
    if (std::fclose(stream) || !written || !MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temporary.c_str());
        throw std::runtime_error("Could not save. Check free space and try again.");
    }
}
// Splits text into lines without their line breaks. Empty lines are kept.
inline std::vector<std::wstring> textLines(const std::wstring& text) {
    std::vector<std::wstring> lines; std::wstring line;
    for (wchar_t c : text) {
        if (c == L'\n') { if (!line.empty() && line.back() == L'\r') line.pop_back(); lines.push_back(line); line.clear(); }
        else line += c;
    }
    if (!line.empty()) { if (line.back() == L'\r') line.pop_back(); lines.push_back(line); }
    return lines;
}
}
