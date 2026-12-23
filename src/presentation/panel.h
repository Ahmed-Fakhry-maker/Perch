#pragma once
#include "../platform/windows_util.h"
#include "compact_parts.h"
#include "theme.h"
#include "tool_panel.h"
#include <vector>

namespace dayapp { namespace ui {
// The common frame of a tool inside the notch: its window, colors, scale, messages, and Escape to go back.
// A tool creates its parts in build() and places them in arrange(), in DIPs. Every tool has the same height;
// see Board for what does not fit.
class Panel {
public:
    virtual ~Panel();
    Panel(const Panel&) = delete;
    Panel& operator=(const Panel&) = delete;
    // Creates the panel inside parent when needed. Returns the control that should have the keyboard.
    HWND show(HWND parent);
    HWND handle() const { return window_; }
    bool visible() const { return window_ && IsWindowVisible(window_); }
    bool translate(MSG& message);
protected:
    Panel(const wchar_t* className, const wchar_t* title);

    virtual void build() = 0;                  // creates the parts
    virtual void arrange(int width) = 0;       // places them for this width
    virtual HWND first() = 0;                  // the control that gets the keyboard when the panel is shown
    virtual void opened() {}                   // each time the panel is shown
    virtual void command(int id, int code) { (void)id; (void)code; }
    virtual void timer(UINT_PTR id) { (void)id; }
    virtual bool key(const MSG& message) { (void)message; return false; } // before Escape and Enter
    virtual void scrolled(HWND track, int position) { (void)track; (void)position; } // a page track asks for another position
    virtual bool header(ToolHeader& header) { (void)header; return false; } // its own tabs and buttons, in place of its category's
    virtual void picked(int tab) { (void)tab; }                             // one of them was chosen; firstToolButton and up are buttons
    virtual LRESULT message(UINT message, WPARAM w, LPARAM l, bool& handled) { (void)message; (void)w; (void)l; handled = false; return 0; }

    void place(HWND control, int x, int y, int width, int height); // inside arrange(): x from the panel's left edge
    void relayout();
    void say(const std::wstring& text, bool error = false) { sayInNotch(window_, text, error); } // over the tabs, for a few seconds

    int px(int value) const { return MulDiv(value, dpi_, 96); }
    static void setText(HWND control, const std::wstring& text);
    static int selected(HWND combo) { return static_cast<int>(SendMessageW(combo, CB_GETCURSEL, 0, 0)); }

    HWND window_ = nullptr;
    int dpi_ = 96;
    Parts parts; // tabs, tiles, cards, switches, rings and tracks
private:
    std::wstring className_, title_;
    Palette palette_;
    HBRUSH canvas_ = nullptr, field_ = nullptr;
    bool arranging_ = false, built_ = false;
    void makeBrushes();
    void layout();
    LRESULT dispatch(UINT message, WPARAM w, LPARAM l);
    static LRESULT CALLBACK procedure(HWND hwnd, UINT message, WPARAM w, LPARAM l);
};
} }
