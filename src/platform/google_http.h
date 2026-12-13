#pragma once
#include "windows_util.h"
#include <atomic>
#include <map>
#include <memory>
#include <cstdint>

namespace dayapp {
struct GoogleHttpResponse {
    unsigned status=0;
    std::string body;
    std::wstring etag;
    int retryAfter=0;
    std::int64_t serverTimeMilliseconds=0;
};
class GoogleHttp {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    GoogleHttp();
    ~GoogleHttp();
    void cancel();
    void reset();
    bool cancelled() const;
    GoogleHttpResponse request(const std::wstring& host,const std::wstring& path,const wchar_t* method,
        const std::string& body={},const std::string& token={},const std::wstring& etag={},bool form=false);
};
}
