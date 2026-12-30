#pragma once
#include <algorithm>
#include <cstdint>
#include <cwctype>
#include <string>
#include <vector>

namespace dayapp {
// What the dock knows about one top-level window, read from Windows.
struct WindowFacts {
    std::uintptr_t id = 0;          // the HWND
    std::wstring title, path;       // path: the program, such as C:\Windows\notepad.exe
    bool visible = false, toolWindow = false, appWindow = false, owned = false, cloaked = false, minimized = false;
    bool ownProcess = false;        // Perch's own windows stay off the dock
};
// The same rules the taskbar follows: visible, titled, not hidden on another desktop, and not a helper window.
inline bool onDock(const WindowFacts& w) {
    if (!w.visible || w.cloaked || w.ownProcess || w.title.empty() || w.path.empty()) return false;
    if (w.appWindow) return true;
    return !w.toolWindow && !w.owned;
}
inline std::wstring dockKey(const std::wstring& path) {
    std::wstring key = path;
    for (auto& c : key) c = c == L'/' ? L'\\' : static_cast<wchar_t>(std::towlower(c));
    return key;
}
// "Notepad" from C:\Windows\notepad.exe, when the program gives no better name.
inline std::wstring programName(const std::wstring& path) {
    auto slash = path.find_last_of(L"\\/");
    std::wstring name = path.substr(slash == std::wstring::npos ? 0 : slash + 1);
    auto dot = name.find_last_of(L'.');
    if (dot != std::wstring::npos && dot > 0) name.erase(dot);
    if (!name.empty()) name[0] = static_cast<wchar_t>(std::towupper(name[0]));
    return name;
}
// Takes the entry at `from` out of the list and puts it back at `to`; the others close up around it.
template <class T> void moveWithin(std::vector<T>& list, std::size_t from, std::size_t to) {
    if (from >= list.size() || to >= list.size() || from == to) return;
    if (from < to) std::rotate(list.begin() + from, list.begin() + from + 1, list.begin() + to + 1);
    else std::rotate(list.begin() + to, list.begin() + from, list.begin() + from + 1);
}
// Where a kept program being dragged lands: the kept place whose middle is nearest the pointer.
inline std::size_t dropPlace(const std::vector<long>& middles, long x) {
    std::size_t best = 0;
    for (std::size_t i = 1; i < middles.size(); ++i) {
        long now = middles[i] > x ? middles[i] - x : x - middles[i], was = middles[best] > x ? middles[best] - x : x - middles[best];
        if (now < was) best = i;
    }
    return best;
}
// How the dock's bar is painted. The glass theme lets the screen behind show through, blurred and uncolored:
// only a neutral gray shade, no hue, deep enough for light text over a white window, and a bright rim along the top. Where Windows
// cannot blur, the glass theme is the dark theme and the bar is solid. High contrast always gets the solid bar.
constexpr unsigned char glassShade = 170; // of 255: the neutral shade over the blurred screen, for the notch and the dock.
// Over a white window that leaves a gray dark enough for Glass's quieter text to keep 4.5:1.
struct DockLook {
    bool glass = false;      // the gloss and rim of glass
    bool blur = false;       // Windows blurs what is behind the bar
    unsigned char fill = 240; // how much of the bar's color covers what is behind, of 255; neutral black when glass
};
inline DockLook dockLook(bool glassShows, bool highContrast) {
    DockLook look;
    if (highContrast) { look.fill = 255; return look; }
    if (!glassShows) return look;
    look.glass = look.blur = true;
    look.fill = glassShade;
    return look;
}
struct DockItem {
    std::wstring key, path, name;
    bool pinned = false;
    std::vector<std::uintptr_t> windows; // in the order Windows lists them, which is front to back
    bool running() const { return !windows.empty(); }
};
// The window one turn of the wheel over a program brings forward. While none of its windows is in front, the
// front one of them. After that, one after another in a steady order, so each turn reaches the next window
// and turning back returns. step is 1 for down and -1 for up.
inline std::uintptr_t nextWindow(const std::vector<std::uintptr_t>& frontToBack, std::uintptr_t inFront, int step) {
    if (frontToBack.empty()) return 0;
    std::vector<std::uintptr_t> steady = frontToBack;
    std::sort(steady.begin(), steady.end());
    auto at = std::find(steady.begin(), steady.end(), inFront);
    if (at == steady.end()) return frontToBack.front();
    long n = static_cast<long>(steady.size()), next = (static_cast<long>(at - steady.begin()) + step) % n;
    return steady[static_cast<std::size_t>(next < 0 ? next + n : next)];
}
// Pinned programs first, in the order they were pinned, then the others in the order they started.
class DockModel {
    std::vector<std::wstring> pinned_;  // paths
    std::vector<std::wstring> seen_;    // keys of running programs, oldest first
    std::vector<DockItem> items_;
public:
    static constexpr std::size_t most = 16;
    const std::vector<DockItem>& items() const { return items_; }
    const std::vector<std::wstring>& pinned() const { return pinned_; }
    bool isPinned(const std::wstring& path) const {
        auto key = dockKey(path);
        return std::any_of(pinned_.begin(), pinned_.end(), [&](const std::wstring& p) { return dockKey(p) == key; });
    }
    void pin(const std::wstring& path) { if (!path.empty() && !isPinned(path) && pinned_.size() < most) pinned_.push_back(path); }
    void unpin(const std::wstring& path) {
        auto key = dockKey(path);
        pinned_.erase(std::remove_if(pinned_.begin(), pinned_.end(), [&](const std::wstring& p) { return dockKey(p) == key; }), pinned_.end());
    }
    // Puts the kept program at place `from` at place `to`. The dock shows the new order at once,
    // before Windows is read again. False when nothing moves.
    bool move(std::size_t from, std::size_t to) {
        if (from >= pinned_.size() || to >= pinned_.size() || from == to) return false;
        moveWithin(pinned_, from, to);
        bool shown = items_.size() >= pinned_.size() && std::all_of(items_.begin(), items_.begin() + pinned_.size(), [](const DockItem& i) { return i.pinned; });
        if (shown) moveWithin(items_, from, to);
        return true;
    }
    // name(path) gives a program's own name, such as "Notepad", or "" to use the file name.
    template <class Namer> void update(const std::vector<WindowFacts>& windows, Namer name) {
        std::vector<DockItem> next;
        auto find = [&](const std::wstring& key) -> DockItem* { for (auto& i : next) if (i.key == key) return &i; return nullptr; };
        for (const auto& path : pinned_) {
            DockItem item; item.key = dockKey(path); item.path = path; item.pinned = true;
            if (!find(item.key)) next.push_back(item);
        }
        std::vector<std::wstring> running;
        for (const auto& w : windows) {
            if (!onDock(w)) continue;
            auto key = dockKey(w.path);
            if (std::find(running.begin(), running.end(), key) == running.end()) running.push_back(key);
            if (std::find(seen_.begin(), seen_.end(), key) == seen_.end()) seen_.push_back(key);
        }
        seen_.erase(std::remove_if(seen_.begin(), seen_.end(), [&](const std::wstring& k) { return std::find(running.begin(), running.end(), k) == running.end(); }), seen_.end());
        for (const auto& key : seen_) if (!find(key)) { DockItem item; item.key = key; next.push_back(item); }
        for (const auto& w : windows) {
            if (!onDock(w)) continue;
            DockItem* item = find(dockKey(w.path));
            if (!item) continue;
            if (item->path.empty()) item->path = w.path;
            item->windows.push_back(w.id);
        }
        if (next.size() > most) next.resize(most);
        for (auto& item : next) { item.name = name(item.path); if (item.name.empty()) item.name = programName(item.path); }
        items_ = std::move(next);
    }
    // The pinned list as one setting: paths separated by "|", which a path cannot contain.
    std::wstring saved() const {
        std::wstring text;
        for (const auto& p : pinned_) { if (!text.empty()) text += L'|'; text += p; }
        return text;
    }
    void load(const std::wstring& text) {
        pinned_.clear();
        std::size_t start = 0;
        while (start <= text.size()) {
            auto end = text.find(L'|', start);
            auto path = text.substr(start, end == std::wstring::npos ? std::wstring::npos : end - start);
            pin(path);
            if (end == std::wstring::npos) break;
            start = end + 1;
        }
    }
};
// Whether the dock should step aside: a window in front covers its place, or fills the screen.
struct Box { long left = 0, top = 0, right = 0, bottom = 0; };
inline bool overlaps(const Box& a, const Box& b) { return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom; }
inline bool covers(const Box& window, const Box& screen) { return window.left <= screen.left && window.top <= screen.top && window.right >= screen.right && window.bottom >= screen.bottom; }
// A game or a video fills the screen without being maximized, and the dock never covers it. Once the taskbar
// is hidden a maximized window fills the screen too; that one is not full screen, and the dock comes back over it.
inline bool fullScreen(const Box& window, const Box& screen, bool maximized) { return !maximized && covers(window, screen); }
// The pointer calls the dock back from the bottom edge of the screen: at once below the dock (within `reach` of it),
// or anywhere along the edge once it has rested there for edgeRest milliseconds.
constexpr unsigned long edgeRest = 250;
inline bool onBottomEdge(long x, long y, const Box& screen) { return y >= screen.bottom - 2 && y < screen.bottom && x >= screen.left && x < screen.right; }
inline bool calledBack(bool onEdge, long x, long dockLeft, long dockRight, long reach, unsigned long restedMs) {
    return onEdge && ((x >= dockLeft - reach && x <= dockRight + reach) || restedMs >= edgeRest);
}
}
