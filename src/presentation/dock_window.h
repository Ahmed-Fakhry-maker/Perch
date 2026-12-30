#pragma once
#include "../domain/dock_model.h"
#include "../platform/window_list.h"
#include <functional>
#include <map>
#include <memory>

namespace Gdiplus { class Bitmap; }
namespace dayapp {
// The dock: pinned and open programs in a bar at the bottom of the screen, with previews of
// their windows. It steps aside for full-screen apps, and for windows that need its place.
class DockWindow {
public:
    struct Options { bool previews = true, makeRoom = true, glass = false; };
    struct Actions {
        std::function<void(const std::wstring& path, bool pin)> pin;
        std::function<void(std::size_t from, std::size_t to)> move; // a kept program to a new place
        std::function<void()> settings;      // "Dock settings" in its menu
        std::function<void()> taskbarCreated; // Explorer started again, with a new taskbar
    };
    DockWindow(WindowList& list, DockModel& model, const Options& options, Actions actions);
    ~DockWindow();
    DockWindow(const DockWindow&) = delete;
    DockWindow& operator=(const DockWindow&) = delete;
    void show(bool on);
    bool on() const { return on_; }
    void refresh(); // reads the windows again and redraws
private:
    enum { Poll = 1, Hover, IdNew = 1, IdPin, IdUnpin, IdClose, IdSettings, IdLeft, IdRight, IdWindow = 100 };
    struct Thumb { std::uintptr_t window = 0; void* handle = nullptr; RECT cell{}, picture{}, close{}; std::wstring title; bool minimized = false; };
    WindowList& list_;
    DockModel& model_;
    const Options& options_;
    Actions actions_;
    HWND window_ = nullptr, preview_ = nullptr;
    int dpi_ = 96, hover_ = -1, pressed_ = -1, previewItem_ = -1, thumbHover_ = -1, polls_ = 0;
    bool on_ = false, revealed_ = false, tracking_ = false, previewTracking_ = false;
    bool blurred_ = false, shaped_ = false; // Windows blurs behind the glass bar, and the window is cut to its shape
    // A kept program being dragged: the one pressed (pressed_), where it would land, and the pointer.
    bool dragging_ = false;
    int dropAt_ = -1;
    POINT pressAt_{}, dragAt_{};
    std::uint64_t touchedAt_ = 0;
    RECT place_{};                          // the dock on the screen, in pixels
    std::vector<RECT> slots_;               // each program, in the dock's own pixels
    std::map<std::wstring, std::shared_ptr<Gdiplus::Bitmap>> icons_;
    std::vector<Thumb> thumbs_;
    std::wstring shownText_;

    int px(int dips) const { return MulDiv(dips, dpi_, 96); }
    void create();
    void position();
    void draw();
    void drawPreview(HDC dc);
    int hit(POINT client) const;
    void reveal(bool visible);
    void poll();
    void click(int item);
    void menu(int item);
    int kept() const;            // how many of the first places are kept programs
    int landing(long x) const;   // the kept place a drag over x would land in
    void drag(POINT client);
    void endDrag(bool drop);
    void move(int from, int to);
    void openPreview(int item);
    void closePreview();
    std::shared_ptr<Gdiplus::Bitmap> picture(const DockItem& item);
    static LRESULT CALLBACK dockProc(HWND, UINT, WPARAM, LPARAM);
    static LRESULT CALLBACK previewProc(HWND, UINT, WPARAM, LPARAM);
    LRESULT dockMessage(UINT, WPARAM, LPARAM);
    LRESULT previewMessage(UINT, WPARAM, LPARAM);
};
}
