#pragma once
#ifndef PICOJSON_USE_LOCALE
#define PICOJSON_USE_LOCALE 0
#endif
#include "../../third_party/picojson/picojson.h"
#include "../domain/lyrics.h"
#include "../platform/windows_util.h"
#include <cmath>

namespace dayapp {
struct FoundLyrics { bool found = false, instrumental = false, timed = false; std::vector<LyricLine> lines; };
namespace lyrics_detail {
inline std::wstring text(const picojson::value& v, const char* name) {
    return v.contains(name) && v.get(name).is<std::string>() ? fromUtf8(v.get(name).get<std::string>()) : std::wstring();
}
inline bool instrumental(const picojson::value& v) { return v.contains("instrumental") && v.get("instrumental").is<bool>() && v.get("instrumental").get<bool>(); }
// Timed lyrics of about the same length come first, then any timed lyrics, then plain ones.
inline int score(const picojson::value& v, double seconds) {
    if (!v.is<picojson::object>()) return 0;
    int value = !text(v, "syncedLyrics").empty() ? 4 : !text(v, "plainLyrics").empty() ? 2 : instrumental(v) ? 1 : 0;
    if (value && seconds > 0 && v.contains("duration") && v.get("duration").is<double>() && std::fabs(v.get("duration").get<double>() - seconds) <= 3) value += 8;
    return value;
}
}
// One LRCLIB record, or the best record of a search answer for a song about `seconds` long (0 when unknown).
inline FoundLyrics parseLyrics(const std::string& json, double seconds = 0) {
    using namespace lyrics_detail;
    FoundLyrics result;
    picojson::value root;
    if (!picojson::parse(root, json).empty()) return result;
    const picojson::value* best = &root;
    if (root.is<picojson::array>()) {
        int top = 0; best = nullptr;
        for (const auto& item : root.get<picojson::array>()) { int s = score(item, seconds); if (s > top) { top = s; best = &item; } }
        if (!best) return result;
    }
    if (!best->is<picojson::object>()) return result;
    auto timed = parseLrc(text(*best, "syncedLyrics"));
    if (!timed.empty()) { result.found = result.timed = true; result.lines = timed; return result; }
    auto plain = text(*best, "plainLyrics");
    if (!plain.empty()) { result.found = true; result.lines = plainLines(plain); return result; }
    if (instrumental(*best)) result.found = result.instrumental = true;
    return result;
}
}
