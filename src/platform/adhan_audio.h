#pragma once
#include "windows_util.h"
#include <mmsystem.h>

namespace dayapp {
// Stream the embedded recording through Windows' MP3 decoder; no audio worker or cache.
class AdhanAudio {
    MCIDEVICEID device=0;
    std::wstring temporary;
public:
    AdhanAudio()=default;
    AdhanAudio(const AdhanAudio&)=delete;
    AdhanAudio& operator=(const AdhanAudio&)=delete;
    ~AdhanAudio(){stop();}
    void stop() {
        if(device){mciSendCommandW(device,MCI_CLOSE,MCI_WAIT,0);device=0;}
        if(!temporary.empty()){DeleteFileW(temporary.c_str());temporary.clear();}
    }
    bool play(const std::wstring& custom) {
        stop();
        auto attributes=GetFileAttributesW(custom.c_str());
        if(attributes!=INVALID_FILE_ATTRIBUTES&&!(attributes&FILE_ATTRIBUTE_DIRECTORY)&&open(custom))return true;
        auto resource=FindResourceW(nullptr,MAKEINTRESOURCEW(3),RT_RCDATA);
        if(!resource)return false;
        auto data=LockResource(LoadResource(nullptr,resource));
        DWORD size=SizeofResource(nullptr,resource),written=0;
        wchar_t path[MAX_PATH]{},file[MAX_PATH]{};
        if(!data||!size||!GetTempPathW(MAX_PATH,path)||!GetTempFileNameW(path,L"tda",0,file))return false;
        temporary=file;
        HANDLE output=CreateFileW(file,GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_TEMPORARY,nullptr);
        if(output==INVALID_HANDLE_VALUE){stop();return false;}
        bool saved=WriteFile(output,data,size,&written,nullptr)&&written==size;
        CloseHandle(output);
        if(!saved){stop();return false;}
        if(open(temporary))return true;
        stop();return false;
    }
private:
    bool open(const std::wstring& path) {
        MCI_OPEN_PARMSW parameters{};
        parameters.lpstrDeviceType=L"mpegvideo";parameters.lpstrElementName=path.c_str();
        if(mciSendCommandW(0,MCI_OPEN,MCI_OPEN_TYPE|MCI_OPEN_ELEMENT|MCI_WAIT,reinterpret_cast<DWORD_PTR>(&parameters)))return false;
        device=parameters.wDeviceID;
        MCI_PLAY_PARMS play{};
        if(mciSendCommandW(device,MCI_PLAY,0,reinterpret_cast<DWORD_PTR>(&play))){
            mciSendCommandW(device,MCI_CLOSE,MCI_WAIT,0);device=0;return false;
        }
        return true;
    }
};
}
