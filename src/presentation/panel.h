#pragma once
#include "../platform/windows_util.h"
#include "compact_parts.h"
#include "responsive_layout.h"
#include "theme.h"
#include "tool_panel.h"
#include <vector>

namespace dayapp { namespace ui {
// The common frame of a tool inside the notch: fonts, colors, rounded buttons, readable checkboxes,
// scrolling, Escape to go back and the height the notch must make room for. A tool creates its
// controls in build() and places them in arrange(), top to bottom, in DIPs.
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
    enum class Font { Normal, Small, Strong, Title, Huge };
    Panel(const wchar_t* className, const wchar_t* title);

    virtual void build() = 0;                  // creates the controls
    virtual int arrange(int width) = 0;        // places them for this content width; returns the height they need
    virtual HWND first() = 0;                  // the control that gets the keyboard when the panel is shown
    virtual void opened() {}                   // each time the panel is shown
    virtual void command(int id, int code) { (void)id; (void)code; }
    virtual void timer(UINT_PTR id) { (void)id; }
    virtual bool key(const MSG& message) { (void)message; return false; } // before Escape and Enter
    virtual bool draw(const DRAWITEMSTRUCT& item) { (void)item; return false; } // owner-drawn controls other than buttons
    virtual void scrolled(HWND track, int position) { (void)track; (void)position; } // a page track asks for another position
    virtual bool compact() const { return false; } // true: arrange() gets the whole width, with no margins
    virtual bool header(ToolHeader& header) { (void)header; return false; } // its own tabs and buttons, in place of its category's
    virtual void picked(int tab) { (void)tab; }                             // one of them was chosen; firstToolButton and up are buttons
    virtual bool primary(int id) const { (void)id; return false; } // buttons drawn in the accent color
    virtual LRESULT message(UINT message, WPARAM w, LPARAM l, bool& handled) { (void)message; (void)w; (void)l; handled = false; return 0; }

    HWND label(const std::wstring& text, Font font = Font::Normal, DWORD style = 0);
    HWND button(const std::wstring& text, int id);
    HWND check(const std::wstring& text, int id, bool on);
    HWND choice(int id, const std::vector<std::wstring>& items, int selected);
    HWND field(int id, const std::wstring& hint, int limit = 128, DWORD style = ES_AUTOHSCROLL);
    HWND art(int id, const std::wstring& name); // an owner-drawn picture, drawn by draw(); name is for screen readers
    HWND control(const wchar_t* kind, const std::wstring& text, int id, DWORD style, DWORD exStyle = 0);

    void place(HWND control, int x, int y, int width, int height); // inside arrange(): x from the content's left edge
    void relayout();
    void say(const std::wstring& text, bool error = false); // the status line, when the tool has one
    HWND status() const { return status_; }
    void useStatus(HWND line) { status_ = line; }

    int px(int value) const { return MulDiv(value, dpi_, 96); }
    HFONT font(Font kind) const { return fonts_[static_cast<int>(kind)]; }
    void setFont(HWND control, Font kind);
    static void setText(HWND control, const std::wstring& text);
    static bool checked(HWND box) { return SendMessageW(box, BM_GETCHECK, 0, 0) == BST_CHECKED; }
    static void setChecked(HWND box, bool on) { SendMessageW(box, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0); }
    static int selected(HWND combo) { return static_cast<int>(SendMessageW(combo, CB_GETCURSEL, 0, 0)); }
    // text: what to show instead of the window text, which may say more for screen readers. "" shows none.
    void drawButton(const DRAWITEMSTRUCT& item, bool accent, bool on = false, const wchar_t* text = nullptr);
    void chevron(HDC dc, const RECT& r, bool right, COLORREF c) const; // a small arrow in the middle of r
    void redraw(HWND control) const { if (control) InvalidateRect(control, nullptr, FALSE); }

    HWND window_ = nullptr;
    Palette palette;
    int dpi_ = 96;
    Parts parts; // the compact notch's tabs, tiles, cards, switches, rings and tracks
private:
    struct Placement { HWND control; int x, y, width, height; };
    std::wstring className_, title_;
    HFONT fonts_[5]{};
    HBRUSH canvas_ = nullptr, surface_ = nullptr;
    HWND status_ = nullptr;
    bool statusError_ = false, arranging_ = false, built_ = false;
    std::vector<Placement> placements_;
    std::vector<std::pair<HWND, Font>> fontOf_;
    ResponsiveLayout viewport_;
    void makeFonts();
    void makeBrushes();
    void layout();
    LRESULT dispatch(UINT message, WPARAM w, LPARAM l);
    static LRESULT CALLBACK procedure(HWND hwnd, UINT message, WPARAM w, LPARAM l);
};
} }
