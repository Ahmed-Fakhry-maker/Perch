#pragma once
#include "../platform/windows_util.h"
#include "compact_layout.h"
#include "motion.h"
#include "theme.h"
#include <functional>
#include <map>
#include <vector>

namespace dayapp { namespace ui {
// The shared parts of the compact notch: tabs, tiles, setting cards, switches, buttons, progress rings and page tracks.
// Each one is a native Windows control with only its painting replaced. The keyboard works as in any window, and
// screen readers hear a button, a checkbox, a choice, a progress bar or a scroll bar with its name and value.
// The window that holds the controls owns one Parts object, which must outlive them.
class Parts;
enum class Type { Small, SmallStrong, Body, Strong, Large, Huge }; // 13, 13 semibold, 15, 15 semibold, 18 semibold and 28 semibold
// What a screen draws on one of its own cards. Everything is in DIPs from the card's corner, as in the design.
class Canvas {
    const Parts& parts_; int radius_ = compact::cardRadius;
    HWND control_ = nullptr;
    friend class Parts;
public:
    enum class Side { Left, Center, Right };
    HDC dc; const Palette& p; int width, height;
    double heat; bool enabled; // heat: how much the pointer lights it, from 0 to 1
    Canvas(const Parts& parts, HDC target, const Palette& palette, int w, int h, double hot, bool on) : parts_(parts), dc(target), p(palette), width(w), height(h), heat(hot), enabled(on) {}
    void card(bool chosen = false, int radius = compact::cardRadius); // the whole control
    // The same in another color when chosen, such as the accent. Being chosen fades in, or slides across a group (Parts::group).
    void card(bool chosen, int radius, COLORREF chosenColor);
    double chosen(bool mine) const; // how chosen it looks just now, from 0 to 1, for blending its text colors
    void box(double x, double y, double w, double h, double r, COLORREF c) const;
    void text(const std::wstring& text, double x, double y, double right, Type type, COLORREF c, Side side = Side::Left) const; // one line; ends with "..." when it does not fit
    // Broken between words over at most `lines` lines, `step` apart. Returns how many it took.
    int lines(const std::wstring& text, double x, double y, double right, int lines, double step, Type type, COLORREF c) const;
    int measure(const std::wstring& text, Type type) const;
    void icon(Icon icon, double x, double y, double size, COLORREF c, bool filled = false) const;
    void bar(double x, double y, double w, double share, COLORREF c) const; // 6 high
    void ring(double x, double y, double size, double share, COLORREF c) const;
    void toggle(double x, double y, bool on) const; // a switch, 34 by 20
    void setting(Icon icon, const std::wstring& title, const std::wstring& line, bool active = false); // a whole card like a setting, but one that only tells
    void curve(const std::vector<double>& shares, double x, double y, double w, double h, COLORREF c) const; // oldest first, each from 0 to 1
    COLORREF accent() const { return !enabled ? p.disabledText : p.highContrast ? p.text : p.accent; }
    COLORREF text() const { return enabled ? p.text : p.disabledText; }
    COLORREF muted() const { return enabled ? p.muted : p.disabledText; }
};
using Painter = std::function<void(Canvas&)>;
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
    HWND headerButton(int id, Icon icon, const std::wstring& name, bool onCard = false, bool filled = false);
    HWND row(int id, Icon icon, const std::wstring& title, const std::wstring& state = L""); // one line, 36 high, with its state at the right
    // A detail with its name above its value: a button that opens something, a drop-down list, or a 24-hour time.
    // The last two are the native controls, drawn as a card, so typing and the arrow keys work in them as usual.
    HWND value(int id, Icon icon, const std::wstring& title, const std::wstring& text);
    // setting: with the name in front and an arrow, as on the settings screens.
    HWND choice(int id, Icon icon, const std::wstring& title, const std::vector<std::wstring>& items, int selected, bool setting = false);
    HWND time(int id, Icon icon, const std::wstring& title, const std::wstring& none, bool setting = false); // none: what it says while disabled
    HWND number(int id, const std::wstring& title, const std::wstring& unit); // a tall card with a large number to type
    HWND slider(int id, const std::wstring& name, int most); // sends WM_HSCROLL to the parent, as every trackbar does
    // A card that a screen paints itself. name is what screen readers say; a picture cannot be clicked and lies under the other parts.
    HWND picture(const std::wstring& name, Painter painter);
    HWND press(int id, const std::wstring& name, Painter painter, bool onCard = false);
    // Presses of which one at a time is drawn chosen, as their painters say with Canvas::card, mark or chosen.
    // When the choice moves within the group, its mark slides across from the old one to the new, as in a row of tabs.
    void group(const std::vector<HWND>& presses);
    // A rounded text field. reserve leaves room for a button inside its right end.
    HWND field(int id, const std::wstring& name, const std::wstring& hint, int limit, int reserve = 0);
    HWND ring(int id, Icon icon, const std::wstring& name, bool onCard = false);
    HWND track(int id, const std::wstring& name); // sends WM_VSCROLL to the parent, as every scroll bar does

    void redraw(HWND part) const { if (part) show(part); }
    // The line under a title. active: in the accent color on a tile, or "pressed in" on a header button.
    void state(HWND part, const std::wstring& text, bool active = false);
    void title(HWND part, const std::wstring& text);
    void picture(HWND part, Icon icon);
    void onChosen(HWND part, bool on); // the card below it is drawn in the selected color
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
    enum class Kind { Tab, Category, Option, Tile, Toggle, Card, Row, Value, Choice, Time, Field, Number, Slider, Picture, Press, Action, Header, Ring, Track };
    struct Part {
        Kind kind; Icon icon; std::wstring title, state;
        bool active, arrow, danger, onCard; Look look;
        int grip; // where the pointer holds a track's thumb, or -1
        int reserve; // room inside the right end of a field
        bool onChosen = false;
    };
    friend class Canvas;
    std::map<HWND, Part> parts_;
    std::map<HWND, Painter> painters_;
    HWND parent_ = nullptr, tips_ = nullptr;
    Palette palette_;
    int dpi_ = 96;
    bool glassFonts_ = false; // whether the fonts were made for glass (see ui::textQuality)
    HFONT normal_ = nullptr, small_ = nullptr, smallStrong_ = nullptr;
    mutable HFONT strong_ = nullptr, large_ = nullptr, huge_ = nullptr; // made when first used
    HFONT font(Type type) const;
    void paintSlider(HDC dc, HWND control, const RECT& r) const;
    bool slide(HWND control, Part& part, UINT message, LPARAM l);
    HoverFade hover_;
    // Turning on or off, being chosen or let go, fades rather than jumps; a switch's knob slides.
    mutable HoverFade chosen_{160};
    mutable std::map<HWND, bool> chosenNow_;
    // Choosing another part of a row moves the mark of the chosen one across, from where it was to the new part, and
    // what it passes over lights up as it goes. A row is the tabs, categories or options up to the next group, or a group of presses.
    struct Glide {
        HWND last = nullptr;  // the one chosen last
        double left = -1e9;   // when it was let go, by preciseNow; a choice made right after slides from it
        bool running = false;
        RECT from{};          // where the mark started, in the parent's pixels
        HWND to = nullptr; double start = 0;
        std::vector<HWND> members;
    };
    mutable std::map<HWND, Glide> glides_; // by the first part of each row
    std::map<HWND, HWND> groups_;          // each press in a group, to the first of its group
    HWND rowOf(HWND control) const;
    std::vector<HWND> members(HWND first) const;
    RECT mark(const Glide& glide) const; // where the moving mark is now, in the parent's pixels
    void slide(HWND first, HWND from, HWND to) const;
    struct Shown { double on; bool sliding; RECT mark; }; // mark: the moving mark, in the part's own pixels
    // How chosen a part looks just now: fading in or out, or under the mark sliding along its row.
    Shown shown(HWND control, bool chosen) const;
    void forget(HWND control);

    float px(double value) const { return static_cast<float>(value * dpi_ / 96); }
    int at(double value) const { return static_cast<int>(std::lround(value * dpi_ / 96)); }
    HWND add(const wchar_t* kind, DWORD style, int id, Part part);
    void makeFonts();
    void name(HWND control, const Part& part);
    int textWidth(const std::wstring& text, HFONT font) const; // DIPs
    void write(HDC dc, const std::wstring& text, double x, double y, int right, HFONT font, COLORREF c) const;
    void paint(HDC dc, HWND control, const Part& part, UINT state);
    void paintRing(HDC dc, HWND control, const Part& part, const RECT& r) const;
    static bool native(Kind k) { return k == Kind::Choice || k == Kind::Time || k == Kind::Field || k == Kind::Number; }
    static bool typed(Kind k) { return k == Kind::Field || k == Kind::Number; }
    void dress(HWND control, Part& part);
    void paintNative(HWND control, const Part& part, HDC dc, const RECT& whole) const;
    bool paintInside(HWND control, const Part& part, WPARAM w, UINT message);
    void arrow(HDC dc, int width, COLORREF c) const;
    void paintTrack(HDC dc, HWND control, const RECT& r) const;
    void show(HWND control, bool now = false) const;
    bool trackMouse(HWND control, Part& part, UINT message, LPARAM l);
    static LRESULT CALLBACK procedure(HWND control, UINT message, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR self);
};
} }
