#include "google_calendar_gateway.h"
#include "calendar_json.h"
#include "../platform/google_credentials.h"
#include <algorithm>

namespace dayapp {
namespace {
using Kind=CalendarResult::Kind;
struct Failure:std::runtime_error {
    Kind kind;int retry;
    Failure(Kind kind,const char* message,int retry=0):std::runtime_error(message),kind(kind),retry(retry){}
};
void checkResponse(const GoogleHttpResponse& r) {
    if(r.status>=200&&r.status<300)return;
    if(r.status==401)throw Failure(Kind::Reconnect,"Reconnect Google Calendar to continue.");
    std::string reason;
    try {
        auto json=parseCalendarJson(r.body);
        if(json.is<picojson::object>()&&json.get("error").is<picojson::object>()) {
            const auto& errors=json.get("error").get("errors");
            if(errors.is<picojson::array>()&&!errors.get<picojson::array>().empty())reason=jsonText(errors.get<picojson::array>()[0],"reason");
        }
    } catch(...) {}
    if(r.status==429||r.status>=500||(r.status==403&&(reason=="rateLimitExceeded"||reason=="userRateLimitExceeded")))
        throw Failure(Kind::Retry,"Google is temporarily unavailable or rate limited. Perch will retry.",r.retryAfter);
    if(r.status==404||r.status==410)throw Failure(Kind::Missing,"Calendar event is missing. Choose Sync now to republish it.");
    if(r.status==412)throw Failure(Kind::Retry,"The Calendar event changed during sync. Perch will retry.");
    if(r.status==403)throw Failure(Kind::Attention,"Google denied calendar access. Check the OAuth consent and Calendar API configuration.");
    throw Failure(Kind::Attention,"Google rejected the Calendar request. Check your calendar connection.");
}
picojson::value responseJson(const GoogleHttpResponse& r) {
    checkResponse(r);
    try {return parseCalendarJson(r.body);} catch(...) {throw Failure(Kind::Attention,"Google returned an invalid Calendar response.");}
}
std::wstring etagOf(const GoogleHttpResponse& r) {
    return r.etag.empty()?fromUtf8(jsonText(responseJson(r),"etag")):r.etag;
}
std::string clientForm(const CalendarConfig& c) {
    std::string form="client_id="+urlEncode(toUtf8(c.clientId));
    if(!c.clientSecret.empty())form+="&client_secret="+urlEncode(toUtf8(c.clientSecret));
    return form;
}
bool hasScope(const std::string& scopes,const std::string& needed) {
    return (" "+scopes+" ").find(" "+needed+" ")!=std::string::npos;
}
}
CalendarResult reconcileCalendarEvent(const CalendarWork& w,std::int64_t now,const CalendarRequest& request) {
    try {
        auto action=calendarAction(w,now);
        if(action==CalendarAction::Skip)return {Kind::Removed,{},calendarSkipReason(w,now),0};
        const std::wstring collection=L"/calendar/v3/calendars/"+fromUtf8(urlEncode(toUtf8(w.calendarId)))+L"/events";
        const std::wstring eventPath=collection+L"/"+fromUtf8(urlEncode(toUtf8(w.eventId)));
        auto getOwned=[&]()->GoogleHttpResponse {
            auto r=request(L"GET",eventPath,{},{});auto json=responseJson(r);
            if(jsonText(json,"status")=="cancelled")throw Failure(Kind::Missing,"Calendar event was deleted. Choose Sync now to republish it.");
            if(!calendarOwnsEvent(json,w))throw Failure(Kind::Attention,"Event ownership did not match. Perch left the event unchanged.");
            return r;
        };
        if(action==CalendarAction::Remove) {
            std::wstring etag=w.etag;
            if(!w.remoteKnown)etag=etagOf(getOwned());
            auto r=request(L"DELETE",eventPath,{},etag);
            if(r.status==412) {
                auto owned=getOwned();r=request(L"DELETE",eventPath,{},etagOf(owned));
            }
            if(r.status!=404&&r.status!=410)checkResponse(r);
            return {Kind::Removed,{},L"Not published",0};
        }
        std::string insertBody,patchBody;
        try {insertBody=calendarEventJson(w,true);patchBody=calendarEventJson(w,false);}
        catch(...) {throw Failure(Kind::Attention,"Task text could not be encoded for Google Calendar. Edit its title and retry.");}
        GoogleHttpResponse r;
        if(!w.remoteKnown) {
            r=request(L"POST",collection,insertBody,{});
            if(r.status==409) {
                auto owned=getOwned();
                r=request(L"PATCH",eventPath,patchBody,etagOf(owned));
            }
        } else r=request(L"PATCH",eventPath,patchBody,w.etag);
        if(r.status==412) {
            auto owned=getOwned();r=request(L"PATCH",eventPath,patchBody,etagOf(owned));
        }
        if(r.status==404||r.status==410) {
            if(!w.remoteKnown)throw Failure(Kind::Attention,"The Perch calendar is unavailable. Restore it in Google Calendar, then retry.");
        }
        checkResponse(r);
        return {Kind::Published,etagOf(r),L"Synced",0};
    } catch(const Failure& e) {
        // A cancelled event is also a successful final state for a delete.
        if(e.kind==Kind::Missing&&calendarAction(w,now)==CalendarAction::Remove)return {Kind::Removed,{},L"Not published",0};
        return {e.kind,{},fromUtf8(e.what()),e.retry};
    } catch(const std::exception&) {
        return {Kind::Retry,{},L"Google could not be reached. Perch will retry.",0};
    }
}
struct GoogleCalendarGateway::Impl {
    GoogleHttp http;
    std::string access;
    std::wstring subject,clientId,databaseId;
    std::int64_t expires=0;
    void clear() {if(!access.empty())secureErase(&access[0],access.size());access.clear();subject.clear();clientId.clear();databaseId.clear();expires=0;}
    ~Impl(){clear();}
    void acceptToken(const picojson::value& token) {
        auto value=jsonText(token,"access_token");
        if(value.empty()||value.size()>8192)throw Failure(Kind::Reconnect,"Google did not provide a valid access token.");
        if(!access.empty())secureErase(&access[0],access.size());
        access=value;
        auto life=token.is<picojson::object>()?token.get("expires_in"):picojson::value();
        int seconds=life.is<double>()?static_cast<int>(std::min(86400.0,std::max(0.0,life.get<double>()))):3600;
        expires=currentTime()+seconds;
    }
    picojson::value identity() {
        return responseJson(http.request(L"openidconnect.googleapis.com",L"/v1/userinfo",L"GET",{},access));
    }
    void ensureAccess(const CalendarConfig& c,const std::wstring& expected) {
        if(subject==expected&&clientId==c.clientId&&databaseId==c.databaseId&&!access.empty()&&expires>currentTime()+60)return;
        clear();std::wstring target=googleCredentialTarget(c.databaseId,c.clientId,expected);
        auto refresh=readGoogleToken(target);
        if(refresh.empty())throw Failure(Kind::Reconnect,"Sign in to Google again on this Windows account.");
        GoogleHttpResponse r;
        try {r=http.request(L"oauth2.googleapis.com",L"/token",L"POST",clientForm(c)+"&grant_type=refresh_token&refresh_token="+urlEncode(refresh),{}, {},true);}
        catch(...) {secureErase(&refresh[0],refresh.size());throw;}
        secureErase(&refresh[0],refresh.size());
        if(r.status==400||r.status==401)throw Failure(Kind::Reconnect,"Google sign-in expired or was revoked. Reconnect to continue.");
        auto token=responseJson(r);acceptToken(token);auto user=identity();
        if(fromUtf8(jsonText(user,"sub"))!=expected){clear();throw Failure(Kind::Reconnect,"Google account did not match this database's connection.");}
        auto rotated=jsonText(token,"refresh_token");if(!rotated.empty()){saveGoogleToken(target,rotated);secureErase(&rotated[0],rotated.size());}
        subject=expected;clientId=c.clientId;databaseId=c.databaseId;
    }
    GoogleHttpResponse authorized(const CalendarConfig& c,const std::wstring& expected,const std::wstring& path,const wchar_t* method,const std::string& body={},const std::wstring& etag={}) {
        ensureAccess(c,expected);
        auto r=http.request(L"www.googleapis.com",path,method,body,access,etag);
        if(r.status==401){expires=0;ensureAccess(c,expected);r=http.request(L"www.googleapis.com",path,method,body,access,etag);}
        return r;
    }
};
GoogleCalendarGateway::GoogleCalendarGateway():impl_(new Impl){}
GoogleCalendarGateway::~GoogleCalendarGateway()=default;
void GoogleCalendarGateway::cancel(){impl_->http.cancel();}
void GoogleCalendarGateway::reset(){impl_->http.reset();}
bool GoogleCalendarGateway::hasCredentials(const CalendarConfig& c,const CalendarConnection& connection) {
    if(c.clientId.empty()||connection.subject.empty())return false;
    auto token=readGoogleToken(googleCredentialTarget(c.databaseId,c.clientId,connection.subject));bool present=!token.empty();
    if(present)secureErase(&token[0],token.size());
    return present;
}
CalendarConnection GoogleCalendarGateway::authorize(const CalendarConfig& c,const CalendarConnection& existing) {
    if(c.clientId.empty())throw std::runtime_error("Load a Google Desktop OAuth client JSON file first.");
    impl_->clear();std::string verifier=base64Url(secureRandom(32)),state=base64Url(secureRandom(32)),redirect;
    auto code=googleAuthorizationCode(impl_->http,c.clientId,base64Url(sha256(verifier)),state,redirect);
    auto token=responseJson(impl_->http.request(L"oauth2.googleapis.com",L"/token",L"POST",clientForm(c)+"&grant_type=authorization_code&code="+urlEncode(code)+"&redirect_uri="+urlEncode(redirect)+"&code_verifier="+urlEncode(verifier),{},{},true));
    if(!code.empty())secureErase(&code[0],code.size());
    secureErase(&verifier[0],verifier.size());
    auto scopes=jsonText(token,"scope");
    if(!hasScope(scopes,"https://www.googleapis.com/auth/calendar.app.created")||!hasScope(scopes,"https://www.googleapis.com/auth/calendar.calendarlist.readonly"))
        throw std::runtime_error("Google Calendar permissions were not granted. Connect again and allow both Calendar permissions.");
    impl_->acceptToken(token);auto user=impl_->identity();
    CalendarConnection connection;connection.subject=fromUtf8(jsonText(user,"sub"));connection.email=fromUtf8(jsonText(user,"email"));
    if(connection.subject.empty()||connection.email.empty())throw std::runtime_error("Google did not return the account identity.");
    auto target=googleCredentialTarget(c.databaseId,c.clientId,connection.subject);
    auto refresh=jsonText(token,"refresh_token");if(refresh.empty())refresh=readGoogleToken(target);
    if(refresh.empty())throw std::runtime_error("Google did not grant offline access. Reconnect and allow access.");
    saveGoogleToken(target,refresh);secureErase(&refresh[0],refresh.size());
    impl_->subject=connection.subject;impl_->clientId=c.clientId;impl_->databaseId=c.databaseId;
    if(existing.subject==connection.subject&&!existing.calendarId.empty()) {
        auto r=impl_->authorized(c,connection.subject,L"/calendar/v3/calendars/"+fromUtf8(urlEncode(toUtf8(existing.calendarId))),L"GET");
        auto calendar=responseJson(r);
        if(jsonText(calendar,"description")!="Perch tasks. Database: "+toUtf8(c.databaseId))throw std::runtime_error("Saved Calendar ownership did not match. Reconnect to the original Perch calendar.");
        connection.calendarId=existing.calendarId;return connection;
    }
    // Read calendar metadata only during provisioning; recover a creation whose response was lost.
    std::string page;bool exhausted=false;
    for(int n=0;n<100;++n) {
        auto path=L"/calendar/v3/users/me/calendarList?maxResults=100&showHidden=true&minAccessRole=owner&fields=items(id,description),nextPageToken";
        std::wstring requestPath=path;if(!page.empty())requestPath+=L"&pageToken="+fromUtf8(urlEncode(page));
        auto list=responseJson(impl_->authorized(c,connection.subject,requestPath,L"GET"));
        if(list.is<picojson::object>()&&list.get("items").is<picojson::array>())for(const auto& item:list.get("items").get<picojson::array>()) {
            if(jsonText(item,"description")=="Perch tasks. Database: "+toUtf8(c.databaseId)) {
                // GET with app.created also confirms this OAuth app can manage the calendar.
                auto id=fromUtf8(jsonText(item,"id"));if(id.empty())continue;
                auto r=impl_->authorized(c,connection.subject,L"/calendar/v3/calendars/"+fromUtf8(urlEncode(toUtf8(id))),L"GET");
                checkResponse(r);connection.calendarId=id;return connection;
            }
        }
        page=jsonText(list,"nextPageToken");if(page.empty()){exhausted=true;break;}
    }
    if(!exhausted)throw std::runtime_error("Too many calendars to safely finish setup. No new calendar was created.");
    picojson::object body{{"summary",picojson::value(std::string("Perch"))},{"description",picojson::value("Perch tasks. Database: "+toUtf8(c.databaseId))}};
    auto created=responseJson(impl_->authorized(c,connection.subject,L"/calendar/v3/calendars",L"POST",picojson::value(body).serialize()));
    connection.calendarId=fromUtf8(jsonText(created,"id"));
    if(connection.calendarId.empty())throw std::runtime_error("Google did not return the new calendar ID. Reconnect to recover setup.");
    return connection;
}
CalendarResult GoogleCalendarGateway::synchronize(const CalendarConfig& c,const CalendarWork& w,std::int64_t now) {
    try {
        impl_->ensureAccess(c,w.subject);
        return reconcileCalendarEvent(w,now,[&](const wchar_t* method,const std::wstring& path,const std::string& body,const std::wstring& etag){return impl_->authorized(c,w.subject,path,method,body,etag);});
    } catch(const Failure& e){return {e.kind,{},fromUtf8(e.what()),e.retry};}
    catch(const std::exception&){return {Kind::Retry,{},L"Google could not be reached. Perch will retry.",0};}
}
void GoogleCalendarGateway::disconnect(const CalendarConfig& c,const CalendarConnection& connection) {
    auto subject=connection.subject.empty()?impl_->subject:connection.subject;
    if(subject.empty()){impl_->clear();return;}
    auto target=googleCredentialTarget(c.databaseId,c.clientId,subject);
    std::string token=readGoogleToken(target);std::exception_ptr error;
    try {if(!token.empty()){auto r=impl_->http.request(L"oauth2.googleapis.com",L"/revoke",L"POST","token="+urlEncode(token),{},{},true);if(r.status!=200&&r.status!=400)checkResponse(r);}}
    catch(...){error=std::current_exception();}
    if(!token.empty())secureErase(&token[0],token.size());
    impl_->clear();removeGoogleToken(target);
    if(error)throw std::runtime_error("Local sign-in was removed. Google revocation could not be confirmed; you can remove Perch in your Google account settings.");
}
}
