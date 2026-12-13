#pragma once
#include "../application/calendar_gateway.h"
#include "../platform/google_http.h"
#include <memory>
#include <functional>

namespace dayapp {
using CalendarRequest = std::function<GoogleHttpResponse(const wchar_t*,const std::wstring&,const std::string&,const std::wstring&)>;
CalendarResult reconcileCalendarEvent(const CalendarWork& work,std::int64_t now,const CalendarRequest& request);
class GoogleCalendarGateway final:public CalendarGateway {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    GoogleCalendarGateway();
    ~GoogleCalendarGateway();
    CalendarConnection authorize(const CalendarConfig&,const CalendarConnection&) override;
    CalendarResult synchronize(const CalendarConfig&,const CalendarWork&,std::int64_t) override;
    void disconnect(const CalendarConfig&,const CalendarConnection&) override;
    void cancel() override;
    void reset() override;
    bool hasCredentials(const CalendarConfig&,const CalendarConnection&) override;
};
// A callback is listened for only while the user explicitly connects.
std::string googleAuthorizationCode(GoogleHttp& http,const std::wstring& clientId,
    const std::string& challenge,const std::string& state,std::string& redirectUri);
bool parseGoogleCallback(const std::string& request,const std::string& expectedState,std::string& code,bool& denied);
}
