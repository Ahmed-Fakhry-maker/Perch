#pragma once
#include "extras.h"
#include "panel.h"

namespace dayapp {
class PrayerWindow;
// [Extras] in settings.ini. The core settings keep their own section.
class ExtrasStore {
    std::wstring file_;
public:
    explicit ExtrasStore(const std::wstring& directory) : file_(directory + L"\\settings.ini") {}
    int integer(const wchar_t* key, int fallback) const { return static_cast<int>(GetPrivateProfileIntW(L"Extras", key, fallback, file_.c_str())); }
    bool flag(const wchar_t* key, bool fallback) const { return integer(key, fallback ? 1 : 0) != 0; }
    std::wstring text(const wchar_t* key) const {
        std::wstring value(4096, L'\0');
        DWORD length = GetPrivateProfileStringW(L"Extras", key, L"", &value[0], static_cast<DWORD>(value.size()), file_.c_str());
        value.resize(length); return value;
    }
    void set(const wchar_t* key, const std::wstring& value) const {
        if (!WritePrivateProfileStringW(L"Extras", key, value.c_str(), file_.c_str()))
            throw std::runtime_error("Could not save this setting. Check that your data folder is writable.");
    }
    void set(const wchar_t* key, int value) const { set(key, number(value)); }
};
struct CompanionContext {
    ExtrasHost& host;
    std::wstring directory;
    ExtrasOptions options;
    PrayerWindow& prayers;
    ExtrasStore store;
    HWND messages = nullptr; // a hidden window for Windows notifications, such as the clipboard and power
    // feature: the entry in the notch's list that the tool belongs to, which decides its category and tab.
    void show(ui::Panel& panel, int feature, bool keepOpen = false) {
        HWND parent = host.extrasParent();
        HWND focus = panel.show(parent);
        host.extrasShow(panel.handle(), focus, feature, keepOpen);
    }
};
// One area of companion features. Each adds entries to the notch's feature list and may show
// something in the closed notch. Ids are its own: each area has a block of a hundred.
class Companion {
public:
    explicit Companion(CompanionContext& context) : context_(context) {}
    virtual ~Companion() = default;
    virtual void start() {}
    virtual void features(std::vector<NotchFeature>& list) const = 0;
    virtual bool run(int id) = 0;
    virtual bool open(int id) { return run(id); } // a click on what it shows in the notch
    virtual void tick() {}
    virtual void snapshot(NotchSnapshot& snapshot) { (void)snapshot; }
    virtual void seen(const NotchSnapshot& snapshot) { (void)snapshot; } // once every companion has added to it
    virtual bool translate(MSG& message) { (void)message; return false; }
    virtual bool message(UINT message, WPARAM w, LPARAM l, LRESULT& result) { (void)message; (void)w; (void)l; (void)result; return false; }
    virtual std::vector<std::wstring> running() const { return {}; }
    virtual void stop() {}
protected:
    CompanionContext& context_;
    static NotchFeature feature(int id, ui::Icon icon, NotchCategory category, const wchar_t* name, const wchar_t* words, std::wstring state = L"") {
        NotchFeature f; f.id = id; f.icon = static_cast<int>(icon); f.category = category; f.name = name; f.words = words; f.state = std::move(state); return f;
    }
    static std::wstring onOff(bool on) { return on ? L"On" : L"Off"; }
};
}
