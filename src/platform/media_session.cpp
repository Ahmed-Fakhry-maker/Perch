#include "media_session.h"
#include "windows_util.h"
#include <roapi.h>
#include <windows.media.control.h>
#include <wrl/client.h>
#include <wrl/event.h>
#include <wrl/wrappers/corewrappers.h>
#include <mutex>
#include <thread>

namespace dayapp {
namespace {
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Wrappers::HString;
using Microsoft::WRL::Wrappers::HStringReference;
using namespace ABI::Windows::Foundation;
using namespace ABI::Windows::Media::Control;
using Manager=IGlobalSystemMediaTransportControlsSessionManager;
using Session=IGlobalSystemMediaTransportControlsSession;
struct Event {
    explicit Event(BOOL stays=FALSE):handle(CreateEventW(nullptr,stays,FALSE,nullptr)){}
    HANDLE handle;
    ~Event(){if(handle)CloseHandle(handle);}
};
bool playing(Session* session) {
    ComPtr<IGlobalSystemMediaTransportControlsSessionPlaybackInfo> info;auto status=GlobalSystemMediaTransportControlsSessionPlaybackStatus_Closed;
    return SUCCEEDED(session->GetPlaybackInfo(&info))&&info&&SUCCEEDED(info->get_PlaybackStatus(&status))&&status==GlobalSystemMediaTransportControlsSessionPlaybackStatus_Playing;
}
}

struct MediaSession::Impl {
    Event wake{FALSE},stop{TRUE}; // stop stays set, so every later wait ends at once
    mutable std::mutex guard;
    MediaSample sample;
    int pending=-1; // a MediaCommand waiting for the worker
    std::thread worker;

    // False when the app did not answer in time or Perch is closing.
    template<class T> bool wait(IAsyncOperation<T>* operation) {
        auto done=std::make_shared<Event>(); // a late answer may arrive after this call has returned
        auto handler=Microsoft::WRL::Callback<Microsoft::WRL::Implements<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
            IAsyncOperationCompletedHandler<T>,Microsoft::WRL::FtmBase>>([done](IAsyncOperation<T>*,AsyncStatus){SetEvent(done->handle);return S_OK;});
        if(!handler||FAILED(operation->put_Completed(handler.Get())))return false;
        HANDLE events[]={done->handle,stop.handle};
        return WaitForMultipleObjects(2,events,FALSE,2000)==WAIT_OBJECT_0;
    }
    // What is playing wins over the app Windows would control, which may be a paused one.
    ComPtr<Session> choose(Manager* manager) {
        ComPtr<Session> current;manager->GetCurrentSession(&current);
        if(current&&playing(current.Get()))return current;
        ComPtr<ABI::Windows::Foundation::Collections::IVectorView<GlobalSystemMediaTransportControlsSession*>> all;unsigned count=0;
        if(SUCCEEDED(manager->GetSessions(&all))&&all)all->get_Size(&count);
        for(unsigned i=0;i<count;++i) {
            ComPtr<Session> other;
            if(SUCCEEDED(all->GetAt(i,&other))&&other&&playing(other.Get()))return other;
        }
        return current;
    }
    MediaSample read(Session* session) {
        MediaSample next;
        ComPtr<IAsyncOperation<GlobalSystemMediaTransportControlsSessionMediaProperties*>> asking;
        ComPtr<IGlobalSystemMediaTransportControlsSessionMediaProperties> about;
        if(FAILED(session->TryGetMediaPropertiesAsync(&asking))||!asking||!wait(asking.Get())||FAILED(asking->GetResults(&about))||!about)return next;
        next.present=true;next.playing=playing(session);
        HString title,artist,album;
        if(SUCCEEDED(about->get_Title(title.GetAddressOf())))next.title=title.GetRawBuffer(nullptr);
        if(SUCCEEDED(about->get_Artist(artist.GetAddressOf()))&&artist.IsValid())next.artist=artist.GetRawBuffer(nullptr);
        if(next.title.empty())next.title=next.artist;
        if(SUCCEEDED(about->get_AlbumTitle(album.GetAddressOf()))&&album.IsValid())next.album=album.GetRawBuffer(nullptr);
        ComPtr<IReference<ABI::Windows::Media::MediaPlaybackType>> type;auto kind=ABI::Windows::Media::MediaPlaybackType_Unknown;
        if(SUCCEEDED(about->get_PlaybackType(&type))&&type)type->get_Value(&kind);
        next.video=kind==ABI::Windows::Media::MediaPlaybackType_Video;
        if(next.title.empty())next.title=next.video?L"Video":L"Audio";
        ComPtr<IGlobalSystemMediaTransportControlsSessionPlaybackInfo> info;ComPtr<IReference<double>> rate;
        if(SUCCEEDED(session->GetPlaybackInfo(&info))&&info&&SUCCEEDED(info->get_PlaybackRate(&rate))&&rate&&(FAILED(rate->get_Value(&next.rate))||next.rate<=0))next.rate=1;
        ComPtr<IGlobalSystemMediaTransportControlsSessionPlaybackControls> controls;boolean previous=false,following=false;
        if(info&&SUCCEEDED(info->get_Controls(&controls))&&controls) {
            controls->get_IsPreviousEnabled(&previous);controls->get_IsNextEnabled(&following);
            next.canPrevious=previous!=0;next.canNext=following!=0;
        }
        ComPtr<IGlobalSystemMediaTransportControlsSessionTimelineProperties> line;
        if(SUCCEEDED(session->GetTimelineProperties(&line))&&line) {
            TimeSpan start{},end{},position{};DateTime updated{};
            line->get_StartTime(&start);line->get_EndTime(&end);line->get_Position(&position);line->get_LastUpdatedTime(&updated);
            next.positionMs=std::max<std::int64_t>(0,(position.Duration-start.Duration)/10000);
            next.durationMs=std::max<std::int64_t>(0,(end.Duration-start.Duration)/10000);
            if(next.durationMs>=24LL*3600000)next.durationMs=0; // browsers report a live stream as endless
            next.updated=std::max<std::int64_t>(0,updated.UniversalTime/10000-11644473600000LL);
        }
        return next;
    }
    void publish(MediaSample next) {std::lock_guard<std::mutex> lock(guard);sample=std::move(next);}
    void run() {
        if(FAILED(RoInitialize(RO_INIT_MULTITHREADED)))return;
        {
            ComPtr<IGlobalSystemMediaTransportControlsSessionManagerStatics> factory;ComPtr<Manager> manager;
            ComPtr<IAsyncOperation<GlobalSystemMediaTransportControlsSessionManager*>> asking;
            // Missing before Windows 10 version 1809. Perch then works without it.
            bool ready=SUCCEEDED(RoGetActivationFactory(HStringReference(RuntimeClass_Windows_Media_Control_GlobalSystemMediaTransportControlsSessionManager).Get(),IID_PPV_ARGS(&factory)))&&
                SUCCEEDED(factory->RequestAsync(&asking))&&asking&&wait(asking.Get())&&SUCCEEDED(asking->GetResults(&manager))&&manager;
            HANDLE events[]={stop.handle,wake.handle};
            while(ready&&WaitForMultipleObjects(2,events,FALSE,INFINITE)==WAIT_OBJECT_0+1) {
                auto session=choose(manager.Get());int command=-1;
                {std::lock_guard<std::mutex> lock(guard);std::swap(command,pending);}
                if(command>=0&&session) {
                    ComPtr<IAsyncOperation<bool>> sent;HRESULT asked=E_FAIL;
                    switch(static_cast<MediaCommand>(command)) {
                    case MediaCommand::Toggle:asked=session->TryTogglePlayPauseAsync(&sent);break;
                    case MediaCommand::Previous:asked=session->TrySkipPreviousAsync(&sent);break;
                    case MediaCommand::Next:asked=session->TrySkipNextAsync(&sent);break;
                    }
                    if(SUCCEEDED(asked)&&sent&&wait(sent.Get()))WaitForSingleObject(stop.handle,250); // the app needs a moment to report it
                }
                publish(session?read(session.Get()):MediaSample());
            }
        }
        RoUninitialize();
    }
};
MediaSession::MediaSession():impl_(new Impl){}
MediaSession::~MediaSession() {
    if(impl_->worker.joinable()){SetEvent(impl_->stop.handle);impl_->worker.join();}
}
void MediaSession::request() {
    if(!impl_->wake.handle||!impl_->stop.handle)return;
    if(!impl_->worker.joinable())impl_->worker=std::thread([this]{impl_->run();});
    SetEvent(impl_->wake.handle);
}
void MediaSession::send(MediaCommand command) {{std::lock_guard<std::mutex> lock(impl_->guard);impl_->pending=static_cast<int>(command);}request();}
MediaSample MediaSession::latest() const {std::lock_guard<std::mutex> lock(impl_->guard);return impl_->sample;}
}
