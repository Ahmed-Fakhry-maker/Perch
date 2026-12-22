#pragma once
#include "windows_util.h"
#include <string>

namespace dayapp {
struct WebAnswer { unsigned status = 0; std::string body; std::wstring error; };
// One HTTPS GET with short timeouts, for Perch's opt-in online features. It sends no cookies and
// no details beyond the address. It blocks: call it on a Worker.
WebAnswer webGet(const std::wstring& host, const std::wstring& pathAndQuery, std::size_t limit = 1 << 20);
// For a value in a query, such as a song title: UTF-8, percent-encoded.
std::wstring urlEncode(const std::wstring& text);
}
