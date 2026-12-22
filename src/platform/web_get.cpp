#include "web_get.h"
#include "system_library.h"
#include <winhttp.h>

namespace dayapp {
namespace {
struct Handle {
    HINTERNET value = nullptr;
    decltype(&WinHttpCloseHandle) close = nullptr;
    ~Handle() { if (value && close) close(value); }
};
}
WebAnswer webGet(const std::wstring& host, const std::wstring& path, std::size_t limit) {
    WebAnswer answer;
    SystemLibrary http(L"winhttp.dll");
    auto open = http.get<decltype(&WinHttpOpen)>("WinHttpOpen");
    auto close = http.get<decltype(&WinHttpCloseHandle)>("WinHttpCloseHandle");
    auto timeouts = http.get<decltype(&WinHttpSetTimeouts)>("WinHttpSetTimeouts");
    auto connect = http.get<decltype(&WinHttpConnect)>("WinHttpConnect");
    auto request = http.get<decltype(&WinHttpOpenRequest)>("WinHttpOpenRequest");
    auto send = http.get<decltype(&WinHttpSendRequest)>("WinHttpSendRequest");
    auto receive = http.get<decltype(&WinHttpReceiveResponse)>("WinHttpReceiveResponse");
    auto query = http.get<decltype(&WinHttpQueryHeaders)>("WinHttpQueryHeaders");
    auto read = http.get<decltype(&WinHttpReadData)>("WinHttpReadData");
    if (!open || !close || !timeouts || !connect || !request || !send || !receive || !query || !read) { answer.error = L"Windows has no web access for apps here."; return answer; }
    Handle session{open(L"Perch", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0), close};
    if (!session.value) session.value = open(L"Perch", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0); // before Windows 8.1
    if (!session.value) { answer.error = L"Windows could not start a web request."; return answer; }
    timeouts(session.value, 5000, 8000, 10000, 10000);
    Handle connection{connect(session.value, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0), close};
    Handle call{connection.value ? request(connection.value, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr, close};
    if (!call.value || !send(call.value, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !receive(call.value, nullptr)) {
        answer.error = L"No answer from " + host + L". Check the internet connection.";
        return answer;
    }
    DWORD status = 0, size = sizeof(status);
    query(call.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
    answer.status = status;
    char buffer[8192];
    for (DWORD got = 0; read(call.value, buffer, sizeof(buffer), &got) && got; ) {
        answer.body.append(buffer, got);
        if (answer.body.size() > limit) { answer.body.clear(); answer.error = host + L" sent more than expected."; answer.status = 0; break; }
    }
    return answer;
}
std::wstring urlEncode(const std::wstring& text) {
    static const wchar_t* digits = L"0123456789ABCDEF";
    std::wstring out;
    for (unsigned char c : toUtf8(text)) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') out += static_cast<wchar_t>(c);
        else { out += L'%'; out += digits[c >> 4]; out += digits[c & 15]; }
    }
    return out;
}
}
