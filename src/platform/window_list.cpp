#include "window_list.h"
#include "system_library.h"
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <cwchar>
#include <map>

namespace dayapp {
namespace {
std::wstring processPath(DWORD process) {
    HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process);
    if (!handle) return {};
    wchar_t path[MAX_PATH * 2]{}; DWORD size = MAX_PATH * 2;
    std::wstring result = QueryFullProcessImageNameW(handle, 0, path, &size) ? std::wstring(path, size) : std::wstring();
    CloseHandle(handle);
    return result;
}
class RealWindowList : public WindowList {
    DWORD self_ = GetCurrentProcessId();
    std::map<std::wstring, std::wstring> names_; // by path
    struct Listing { RealWindowList* list; std::vector<WindowFacts> windows; std::map<DWORD, std::wstring> paths; };
    static BOOL CALLBACK each(HWND window, LPARAM data) {
        auto& listing = *reinterpret_cast<Listing*>(data);
        if (!IsWindowVisible(window)) return TRUE;
        WindowFacts f; f.id = reinterpret_cast<std::uintptr_t>(window); f.visible = true;
        LONG_PTR ex = GetWindowLongPtrW(window, GWL_EXSTYLE);
        f.toolWindow = (ex & WS_EX_TOOLWINDOW) != 0; f.appWindow = (ex & WS_EX_APPWINDOW) != 0;
        f.owned = GetWindow(window, GW_OWNER) != nullptr;
        BOOL cloaked = FALSE;
        f.cloaked = SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked;
        f.minimized = IsIconic(window) != FALSE;
        f.title = windowText(window);
        DWORD process = 0; GetWindowThreadProcessId(window, &process);
        wchar_t kind[64]{}; GetClassNameW(window, kind, 64);
        if (!wcscmp(kind, L"ApplicationFrameWindow")) { // a Store app, framed by another process
            HWND core = FindWindowExW(window, nullptr, L"Windows.UI.Core.CoreWindow", nullptr);
            if (core) GetWindowThreadProcessId(core, &process);
        }
        f.ownProcess = process == listing.list->self_;
        auto known = listing.paths.find(process);
        f.path = known != listing.paths.end() ? known->second : (listing.paths[process] = processPath(process));
        listing.windows.push_back(f);
        return TRUE;
    }
public:
    std::vector<WindowFacts> windows() override {
        Listing listing{this, {}, {}};
        EnumWindows(each, reinterpret_cast<LPARAM>(&listing));
        return listing.windows;
    }
    std::wstring name(const std::wstring& path) override {
        auto known = names_.find(path);
        if (known != names_.end()) return known->second;
        std::wstring result;
        SystemLibrary version(L"version.dll");
        auto size = version.get<DWORD (WINAPI*)(LPCWSTR, LPDWORD)>("GetFileVersionInfoSizeW");
        auto read = version.get<BOOL (WINAPI*)(LPCWSTR, DWORD, DWORD, LPVOID)>("GetFileVersionInfoW");
        auto value = version.get<BOOL (WINAPI*)(LPCVOID, LPCWSTR, LPVOID*, PUINT)>("VerQueryValueW");
        DWORD ignored = 0, bytes = size ? size(path.c_str(), &ignored) : 0;
        if (bytes && read && value) {
            std::vector<BYTE> data(bytes);
            struct Language { WORD language, codePage; }* languages = nullptr; UINT length = 0;
            if (read(path.c_str(), 0, bytes, data.data()) && value(data.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<LPVOID*>(&languages), &length) && length >= sizeof(Language)) {
                wchar_t key[64]{}; swprintf_s(key, L"\\StringFileInfo\\%04x%04x\\FileDescription", languages[0].language, languages[0].codePage);
                wchar_t* text = nullptr; UINT chars = 0;
                if (value(data.data(), key, reinterpret_cast<LPVOID*>(&text), &chars) && text && chars > 1) result.assign(text, chars - 1);
            }
        }
        while (!result.empty() && result.back() == L' ') result.pop_back();
        if (result.size() > 40) result.clear(); // a sentence, not a name
        names_[path] = result;
        return result;
    }
    HICON icon(const std::wstring& path, int size) override {
        HICON icon = nullptr;
        SHFILEINFOW info{};
        if (SHGetFileInfoW(path.c_str(), 0, &info, sizeof(info), SHGFI_ICONLOCATION) && info.szDisplayName[0])
            SHDefExtractIconW(info.szDisplayName, info.iIcon, 0, &icon, nullptr, MAKELONG(size, 16));
        if (!icon && SHGetFileInfoW(path.c_str(), 0, &info, sizeof(info), SHGFI_ICON | SHGFI_LARGEICON)) icon = info.hIcon;
        return icon;
    }
    std::uintptr_t foreground() override { return reinterpret_cast<std::uintptr_t>(GetForegroundWindow()); }
    std::wstring title(std::uintptr_t window) override { return windowText(reinterpret_cast<HWND>(window)); }
    void activate(std::uintptr_t id) override {
        HWND window = reinterpret_cast<HWND>(id);
        if (IsIconic(window)) ShowWindowAsync(window, SW_RESTORE);
        SetForegroundWindow(window); // allowed: the click that asked for it came to Perch
    }
    void minimize(std::uintptr_t id) override { ShowWindowAsync(reinterpret_cast<HWND>(id), SW_MINIMIZE); }
    void close(std::uintptr_t id) override { PostMessageW(reinterpret_cast<HWND>(id), WM_CLOSE, 0, 0); }
    bool launch(const std::wstring& path) override {
        return reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32;
    }
    bool real() const override { return true; }
};
// Two made-up programs: notes with one window and a browser with two, plus windows the dock leaves out.
class StandInWindowList : public WindowList {
    std::uintptr_t front_ = 1;
    std::vector<WindowFacts> windows_;
public:
    StandInWindowList() {
        auto add = [&](std::uintptr_t id, const wchar_t* title, const wchar_t* path, bool tool = false, bool owned = false) {
            WindowFacts f; f.id = id; f.title = title; f.path = path; f.visible = true; f.toolWindow = tool; f.owned = owned; windows_.push_back(f);
        };
        add(1, L"Plan.txt - Stand-in notes", L"C:\\Stand-in\\notes.exe");
        add(2, L"Start - Stand-in browser", L"C:\\Stand-in\\browser.exe");
        add(3, L"News - Stand-in browser", L"C:\\Stand-in\\browser.exe");
        add(4, L"Helper", L"C:\\Stand-in\\helper.exe", true);
        add(5, L"Save as", L"C:\\Stand-in\\notes.exe", false, true);
    }
    std::vector<WindowFacts> windows() override { return windows_; }
    std::wstring name(const std::wstring& path) override {
        return path.find(L"notes") != std::wstring::npos ? L"Stand-in notes" : path.find(L"browser") != std::wstring::npos ? L"Stand-in browser" : L"";
    }
    HICON icon(const std::wstring&, int) override { return nullptr; }
    std::uintptr_t foreground() override { return front_; }
    std::wstring title(std::uintptr_t window) override { for (const auto& w : windows_) if (w.id == window) return w.title; return {}; }
    void activate(std::uintptr_t window) override { front_ = window; for (auto& w : windows_) if (w.id == window) w.minimized = false; }
    void minimize(std::uintptr_t window) override { for (auto& w : windows_) if (w.id == window) w.minimized = true; if (front_ == window) front_ = 0; }
    void close(std::uintptr_t window) override {
        windows_.erase(std::remove_if(windows_.begin(), windows_.end(), [&](const WindowFacts& w) { return w.id == window; }), windows_.end());
    }
    bool launch(const std::wstring& path) override {
        WindowFacts f; f.id = 100 + windows_.size(); f.title = L"New - " + name(path); f.path = path; f.visible = true;
        windows_.insert(windows_.begin(), f); front_ = f.id;
        return true;
    }
    bool real() const override { return false; }
};
}
std::unique_ptr<WindowList> makeWindowList(bool real) {
    if (real) return std::unique_ptr<WindowList>(new RealWindowList);
    return std::unique_ptr<WindowList>(new StandInWindowList);
}
}
