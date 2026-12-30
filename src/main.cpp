#include "platform/windows_util.h"
#include "platform/google_time.h"
#include "platform/tray.h"
#include "platform/taskbar.h"
#include "platform/app_settings.h"
#include "infrastructure/sqlite_repository.h"
#include "presentation/window.h"
#include "presentation/message_dialog.h"
#include <shellapi.h>
#include <shlobj.h>
#include <gdiplus.h>
#include <ole2.h>
#include <memory>

namespace {
struct StartupOptions {
    std::wstring directory;
    bool background=false,explicitDirectory=false,portable=false;
};
StartupOptions startupOptions() {
    int argc=0;LPWSTR* argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    if(!argv)throw std::runtime_error("Could not read startup options.");
    StartupOptions options;
    for(int i=1;i<argc;++i){
        if(std::wstring(argv[i])==L"--data-dir"&&i+1<argc){options.directory=argv[++i];options.explicitDirectory=true;}
        else if(std::wstring(argv[i])==L"--background")options.background=true;
        else {LocalFree(argv);throw std::runtime_error("Usage: Perch.exe [--background] [--data-dir <existing-parent-folder/new-folder>]");}
    }
    LocalFree(argv);
    return options;
}
std::wstring dataDirectory(std::wstring directory,bool& portable) {
    if(directory.empty()) {
        wchar_t executable[32768]{};
        DWORD length=GetModuleFileNameW(nullptr,executable,32768);
        if(length&&length<32768) {
            std::wstring folder(executable);folder=folder.substr(0,folder.find_last_of(L"\\/"));
            DWORD marker=GetFileAttributesW((folder+L"\\perch.portable").c_str());
            if(marker!=INVALID_FILE_ATTRIBUTES&&!(marker&FILE_ATTRIBUTE_DIRECTORY)){directory=folder+L"\\data";portable=true;}
        }
    }
    if(directory.empty()) {
        wchar_t path[MAX_PATH]{};
        if(FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,path)))
            throw std::runtime_error("Could not find your local application data folder.");
        directory=std::wstring(path)+L"\\Perch";
    }
    wchar_t absolute[32768]{};
    DWORD size=GetFullPathNameW(directory.c_str(),32768,absolute,nullptr);
    if(!size||size>=32768)throw std::runtime_error("The data folder path is too long.");
    directory=absolute;dayapp::ensureDirectory(directory);return directory;
}
struct MutexHandle {
    HANDLE handle=nullptr;
    ~MutexHandle(){if(handle)CloseHandle(handle);}
};
bool recoverTasks(const std::wstring& directory,const std::wstring& database) {
    auto backup=dayapp::SqliteRepository::newestBackup(directory+L"\\backups");
    if(backup.empty())throw std::runtime_error("The task file is damaged and there is no daily copy to restore. It was left unchanged in the data folder: "+
        dayapp::toUtf8(database));
    auto day=backup.substr(backup.size()-13,10);
    if(!dayapp::ui::confirmMessage(nullptr,L"Restore tasks",L"Your task file is damaged",
        L"Perch can restore the copy saved on "+day+L". Changes made after that copy was saved may be missing.\n\nThe damaged file will be kept in the data folder.",L"Restore copy"))return false;
    auto kept=dayapp::SqliteRepository::restoreBackup(database,backup);
    dayapp::ui::showMessage(nullptr,L"Restore tasks",L"Your tasks are back",L"Restored the copy from "+day+L". The damaged file was kept here:\n"+kept);
    return true;
}
struct ExistingWindow {const wchar_t* property;HWND window=nullptr;};
BOOL CALLBACK findExistingWindow(HWND window,LPARAM parameter) {
    auto& search=*reinterpret_cast<ExistingWindow*>(parameter);
    if(GetPropW(window,search.property)){search.window=window;return FALSE;}
    return TRUE;
}
}

int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR arguments,int) {
    // The one-shot elevated operation never opens the task database or starts the UI.
    if(std::string(arguments)=="--sync-windows-clock") {
        try {return static_cast<int>(dayapp::runClockHelper());}
        catch(...) {return ERROR_GEN_FAILURE;}
    }
    // The guard that puts the taskbar back if Perch stops while its dock hides the taskbar.
    {unsigned long process=0;int state=0;if(dayapp::taskbarGuardArguments(GetCommandLineW(),process,state))return dayapp::runTaskbarGuard(process,state);}
    // Manifest provides DPI awareness; dynamic calls are unnecessary on older SDKs.
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_LISTVIEW_CLASSES|ICC_STANDARD_CLASSES|ICC_DATE_CLASSES};InitCommonControlsEx(&controls);
    Gdiplus::GdiplusStartupInput startup;ULONG_PTR token=0;
    if(Gdiplus::GdiplusStartup(&token,&startup,nullptr)!=Gdiplus::Ok){MessageBoxW(nullptr,L"Could not start Windows graphics.",L"Perch",MB_OK|MB_ICONERROR);return 1;}
    // Drag and drop with Explorer, for the file shelf. Perch still runs if this is unavailable.
    HRESULT ole=OleInitialize(nullptr);
    int result=0;
    try {
        auto options=startupOptions();
        std::wstring directory=dataDirectory(options.directory,options.portable);
        // One writer UI per data folder. Distinct --data-dir instances remain
        // independent, which also isolates tests from the user's real tasks.
        std::wstring canonical=directory;
        for(auto& c:canonical)c=static_cast<wchar_t>(std::towlower(c));
        unsigned long long hash=1469598103934665603ULL;
        for(wchar_t c:canonical){hash^=c;hash*=1099511628211ULL;}
        MutexHandle mutex;
        std::wstring name=L"Local\\Perch.Data."+dayapp::number(hash);
        mutex.handle=CreateMutexW(nullptr,FALSE,name.c_str());
        if(!mutex.handle)throw std::runtime_error("Could not protect your task database from duplicate instances.");
        if(GetLastError()==ERROR_ALREADY_EXISTS){
            if(!options.background) {
                ExistingWindow search{name.c_str()};
                // A simultaneous launch may own the mutex before its window is ready.
                for(int attempt=0;attempt<30&&!search.window;++attempt){EnumWindows(findExistingWindow,reinterpret_cast<LPARAM>(&search));if(!search.window)Sleep(100);}
                if(search.window) {
                    DWORD process=0;GetWindowThreadProcessId(search.window,&process);AllowSetForegroundWindow(process);
                    PostMessageW(search.window,dayapp::restorePerchMessage,0,0);
                } else throw std::runtime_error("Perch is starting for this data folder. Try opening it again shortly.");
            }
        }
        else {
            dayapp::applyWaitingSettings(directory); // settings brought back from a backup, before anything reads them
            std::wstring database=directory+L"\\tasks.db";
            if(dayapp::SqliteRepository::damaged(database)&&!recoverTasks(directory,database)) {
                if(SUCCEEDED(ole))OleUninitialize();
                Gdiplus::GdiplusShutdown(token);return 1;
            }
            dayapp::SqliteRepository repository(database,true);
            // Windows can reopen Perch after an update or an unexpected stop.
            std::wstring again=L"--background";
            if(options.explicitDirectory)again+=L" --data-dir \""+directory+L"\"";
            if(again.size()<RESTART_MAX_CMD_LINE)RegisterApplicationRestart(again.c_str(),0);
            dayapp::AppOptions app;
            app.controlSystem=true;app.network=true;
            app.installed=!options.explicitDirectory&&!options.portable;
            app.synchronizeClock=true;
            app.readMedia=true;
            dayapp::MainWindow application(repository,directory,app);
            HWND window=application.create(instance,options.background);
            if(!SetPropW(window,name.c_str(),reinterpret_cast<HANDLE>(1)))throw std::runtime_error("Could not enable reopening Perch from its shortcut.");
            MSG message{};BOOL next;
            while((next=GetMessageW(&message,nullptr,0,0))>0){
                if(application.translate(message))continue;
                TranslateMessage(&message);DispatchMessageW(&message);
            }
            if(next==-1)result=1;
            if(IsWindow(window))RemovePropW(window,name.c_str());
        }
    } catch(const std::exception& error){
        dayapp::ui::showMessage(nullptr,L"Perch could not start",L"Could not open your tasks",dayapp::fromUtf8(error.what()),true);result=1;
    }
    if(SUCCEEDED(ole))OleUninitialize();
    Gdiplus::GdiplusShutdown(token);return result;
}
