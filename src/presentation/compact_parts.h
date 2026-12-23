#pragma once
#include "../platform/windows_util.h"
#include "compact_layout.h"
#include "motion.h"
#include "theme.h"
#include <map>
#include <vector>

namespace dayapp { namespace ui {
// The shared parts of the compact notch: tabs, tiles, setting cards, switches, buttons, progress rings and page tracks.
// Each one is a native Windows control with only its painting replaced. The keyboard works as in any window, and
// screen readers hear a button, a checkbox, a choice, a progress bar or a scroll bar with its name and value.
// The window that holds the controls owns one Parts object, which must outlive them.
class Parts {
public:
    enum class Look { Primary, Secondary, Quiet, Danger };
    Parts() = default;
    ~Parts();
    Parts(const Parts&) = delete;
    Parts& operator=(const Parts&) = delete;

    // The window that holds the parts, and its colors and scale. Call again when either changes.
    void attach(HWND parent, const Palette& palette, int dpi);

    // Choices in one row; `first` starts a new row of choices. Arrow keys move between them.
    HWND tab(int id, const std::wstring& name, bool chosen, bool first = false);
    HWND category(int id, Icon icon, const std::wstring& name, bool chosen, bool first = false);
    HWND option(int id, Icon icon, const std::wstring& title, bool chosen, bool first = false, const std::wstring& state = L"");
    HWND tile(int id, Icon icon, const std::wstring& title, const std::wstring& state = L"", bool active = false);
    // A setting card. A toggle says On or Off by itself; a card that opens something can show an arrow.
    HWND toggle(int id, Icon icon, const std::wstring& title, bool on);
    HWND card(int id, Icon icon, const std::wstring& title, const std::wstring& state = L"", bool arrow = false, bool danger = false);
    HWND action(int id, const std::wstring& text, Look look, bool onCard = false);
    HWND headerButton(int id, Icon icon, const std::wstring& name, bool onCard = false);
    HWND row(int id, Icon icon, const std::wstring& title, const std::wstring& state = L""); // one line, 36 high, with its state at the right
    // A detail with its name above its value: a button that opens something, a drop-down list, or a 24-hour time.
    // The last two are the native controls, drawn as a card, so typing and the arrow keys work in them as usual.
    HWND value(int id, Icon icon, const std::wstring& title, const std::wstring& text);
    HWND choice(int id, Icon icon, const std::wstring& title, const std::vector<std::wstring>& items, int selected);
    HWND time(int id, Icon icon, const std::wstring& title, const std::wstring& none); // none: what it says while disabled
    // A rounded text field. reserve leaves room for a button inside its right end.
    HWND field(int id, const std::wstring& name, const std::wstring& hint, int limit, int reserve = 0);
    HWND ring(int id, Icon icon, const std::wstring& name, bool onCard = false);
    HWND track(int id, const std::wstring& name); // sends WM_VSCROLL to the parent, as every scroll bar does

    // The line under a title. active: in the accent color on a tile, or "pressed in" on a header button.
    void state(HWND part, const std::wstring& text, bool active = false);
    void title(HWND part, const std::wstring& text);
    void picture(HWND part, Icon icon);
    void wrong(HWND part, bool on); // a red outline on a field
    void tip(HWND part, const std::wstring& text); // shown on hover; empty text removes it
    static bool on(HWND part) { return SendMessageW(part, BM_GETCHECK, 0, 0) == BST_CHECKED; }
    void turn(HWND toggle, bool on);
    void choose(HWND part); // selects a tab or option and clears the others in its row
    void chooseNone(const std::vector<HWND>& row);
    int measure(const std::wstring& text, bool strong = false) { makeFonts(); return textWidth(text, strong ? smallStrong_ : small_); } // of small text, in DIPs
    void progress(HWND ring, double share);
    // Hides the track when everything fits on one page.
    void scroll(HWND track, int total, int page, int position);
    static int scrolled(HWND track, WPARAM request); // the position a WM_VSCROLL asks for

    // Places the tabs of a row in DIPs, keeping the chosen one in view, and cuts off what falls outside the row.
    std::vector<compact::Span> tabRow(const std::vector<HWND>& tabs, int x, int available, int& offset);
    // Answers WM_DRAWITEM. False when the control is not a part.
    bool draw(const DRAWITEMSTRUCT& item);

private:
    enum class Kind { Tab, Category, Option, Tile, Toggle, Card, Row, Value, Choice, Time, Field, Action, Header, Ring, Track };
    struct Part {
        Kind kind; Icon icon; std::wstring title, state;
        bool active, arrow, danger, onCard; Look look;
        int grip; // where the pointer holds a track's thumb, or -1
        int reserve; // room inside the right end of a field
    };
    std::map<HWND, Part> parts_;
    HWND parent_ = nullptr, tips_ = nullptr;
    Palette palette_;
    int dpi_ = 96;
    HFONT normal_ = nullptr, small_ = nullptr, smallStrong_ = nullptr;
    HoverFade hover_;

    float px(double value) const { return static_cast<float>(value * dpi_ / 96); }
    int at(double value) const { return static_cast<int>(std::lround(value * dpi_ / 96)); }
    HWND add(const wchar_t* kind, DWORD style, int id, Part part);
    void makeFonts();
    void name(HWND control, const Part& part);
    int textWidth(const std::wstring& text, HFONT font) const; // DIPs
    void write(HDC dc, const std::wstring& text, double x, double y, int right, HFONT font, COLORREF c) const;
    void paint(HDC dc, HWND control, const Part& part, UINT state);
    void paintRing(HDC dc, HWND control, const Part& part, const RECT& r) const;
    static bool native(Kind k) { return k == Kind::Choice || k == Kind::Time || k == Kind::Field; }
    void dress(HWND control, Part& part);
    void paintNative(HWND control, const Part& part, HDC dc, const RECT& whole) const;
    bool paintInside(HWND control, const Part& part, WPARAM w, UINT message);
    void paintTrack(HDC dc, HWND control, const RECT& r) const;
    void show(HWND control, bool now = false) const;
    bool trackMouse(HWND control, Part& part, UINT message, LPARAM l);
    static LRESULT CALLBACK procedure(HWND control, UINT message, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR self);
};
} }
