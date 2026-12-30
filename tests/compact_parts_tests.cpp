// Builds screens of the "Perch compact" design from the shared parts and uses them the way a person would.
// Run with a folder to save a picture of each screen there. Nothing is shown: the windows stay hidden.
#include "../src/presentation/panel.h"
#include "../src/domain/dock_model.h"
#include <commctrl.h>
#include <oleacc.h>
#include <iostream>
#pragma comment(lib, "oleacc.lib")

using namespace dayapp;
using ui::Icon;
namespace compact = dayapp::ui::compact;
namespace {
int checks = 0;
void expect(bool ok, const std::string& message) { ++checks; if (!ok) throw std::runtime_error(message); }

// Header at the top and content below it, 720 wide, as inside the notch.
class Screen : public ui::Panel {
public:
    enum Id { Back = 10, Pin, Collapse, Tab = 100, Card = 200, Ring = 300, Track };
    std::vector<HWND> tabs, cards; std::vector<int> commands; std::vector<int> positions;
    HWND back = nullptr, pin = nullptr, collapse = nullptr, ring = nullptr, track = nullptr;
    int offset = 0, tabsAt = 122, room = 500, columns = 3; bool tiles = false, home = false;
    ui::Parts& all() { return parts; }
    explicit Screen(const wchar_t* name) : Panel(name, L"Compact parts") {}
    void look(const ui::Palette& colors, int dpi) { dpi_ = dpi; parts.attach(window_, colors, dpi); relayout(); }
    std::function<void(Screen&)> make;
protected:
    void build() override {
        if (!home) back = parts.headerButton(Back, Icon::Back, L"Back");
        make(*this);
        pin = parts.headerButton(Pin, Icon::Pin, L"Keep open"); collapse = parts.headerButton(Collapse, Icon::Collapse, L"Collapse");
    }
    HWND first() override { return cards.empty() ? back : cards.front(); }
    void arrange(int width) override {
        if (back) place(back, 0, 0, 36, 36);
        place(pin, compact::headerButtonX(width, 1), 0, 36, 36); place(collapse, compact::headerButtonX(width, 0), 0, 36, 36);
        auto row = parts.tabRow(tabs, tabsAt, room, offset);
        for (size_t i = 0; i < tabs.size(); ++i) place(tabs[i], row[i].x, compact::tabTop, row[i].width, compact::tabHeight);
        const int top = 44;
        for (size_t i = 0; i < cards.size(); ++i) {
            auto c = compact::column(width, columns, static_cast<int>(i) % columns);
            place(cards[i], c.x, top + (tiles ? 0 : compact::row(static_cast<int>(i) / columns)), c.width, tiles ? compact::contentHeight : compact::rowHeight);
        }
        if (ring) place(ring, 13, top + 13, 70, 70);
        if (track) place(track, width - 12, top + 2, 12, compact::trackHeight);
    }
    void command(int id, int code) override { if (code == BN_CLICKED) commands.push_back(id); }
    void scrolled(HWND bar, int position) override { positions.push_back(position); parts.scroll(bar, 9, 3, position); }
};

struct Picture {
    HDC dc; HBITMAP bitmap; HGDIOBJ old; int width, height;
    Picture(int w, int h) : dc(CreateCompatibleDC(nullptr)), width(w), height(h) {
        BITMAPINFO info{}; info.bmiHeader.biSize = sizeof(info.bmiHeader); info.bmiHeader.biWidth = w; info.bmiHeader.biHeight = -h; info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32;
        void* bits = nullptr; bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0); old = SelectObject(dc, bitmap);
    }
    ~Picture() { SelectObject(dc, old); DeleteObject(bitmap); DeleteDC(dc); }
    COLORREF at(int x, int y) const { return GetPixel(dc, x, y); }
    void save(const std::wstring& path) const {
        Gdiplus::Bitmap image(bitmap, nullptr); CLSID png; CLSIDFromString(L"{557cf406-1a04-11d3-9a73-0000f81ef32e}", &png);
        image.Save(path.c_str(), &png);
    }
};
RECT bounds(HWND child) { RECT r{}; GetWindowRect(child, &r); MapWindowPoints(nullptr, GetParent(child), reinterpret_cast<POINT*>(&r), 2); return r; }
// Each control paints itself, at its place in the panel.
void draw(HWND panel, const Picture& to, COLORREF canvas) {
    RECT all{0, 0, to.width, to.height}; ui::fill(to.dc, all, canvas);
    for (HWND c = GetWindow(panel, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
        if (!(GetWindowLongPtrW(c, GWL_STYLE) & WS_VISIBLE)) continue;
        RECT r = bounds(c); int kept = SaveDC(to.dc);
        HRGN cut = CreateRectRgn(0, 0, 0, 0);
        if (GetWindowRgn(c, cut) != ERROR) { OffsetRgn(cut, r.left, r.top); ExtSelectClipRgn(to.dc, cut, RGN_AND); }
        DeleteObject(cut);
        SetViewportOrgEx(to.dc, r.left, r.top, nullptr); IntersectClipRect(to.dc, 0, 0, r.right - r.left, r.bottom - r.top);
        SendMessageW(c, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(to.dc), PRF_CLIENT);
        RestoreDC(to.dc, kept);
    }
}
std::string hex(COLORREF c) { char t[10]; sprintf(t, "#%02X%02X%02X", GetRValue(c), GetGValue(c), GetBValue(c)); return t; }
double light(COLORREF c) {
    auto part = [](int v) { double s = v / 255.; return s <= .03928 ? s / 12.92 : std::pow((s + .055) / 1.055, 2.4); };
    return .2126 * part(GetRValue(c)) + .7152 * part(GetGValue(c)) + .0722 * part(GetBValue(c));
}
double contrast(COLORREF a, COLORREF b) { double x = light(a), y = light(b); return (std::max(x, y) + .05) / (std::min(x, y) + .05); }
long role(HWND control, std::wstring& name) {
    IAccessible* object = nullptr; VARIANT self{}, answer{}; self.vt = VT_I4; self.lVal = CHILDID_SELF;
    if (FAILED(AccessibleObjectFromWindow(control, static_cast<DWORD>(OBJID_CLIENT), IID_IAccessible, reinterpret_cast<void**>(&object))) || !object) return 0;
    object->get_accRole(self, &answer); BSTR text = nullptr; object->get_accName(self, &text);
    if (text) { name = text; SysFreeString(text); }
    object->Release(); return answer.vt == VT_I4 ? answer.lVal : 0;
}

void settings(Screen& s) {
    int i = 0; for (auto name : {L"General", L"Notch", L"Reminders", L"Dock", L"Your data", L"About"}) { s.tabs.push_back(s.all().tab(Screen::Tab + i, name, i == 0, i == 0)); ++i; }
    auto& p = s.all();
    s.cards = {p.option(200, Icon::Dark, L"Dark", true, true), p.option(201, Icon::Light, L"Light", false), p.option(202, Icon::MatchWindows, L"Match Windows", false),
        p.toggle(203, Icon::Startup, L"Start with Windows", true), p.card(204, Icon::Keyboard, L"Quick capture shortcut", L"Off", true),
        p.card(205, Icon::Exit, L"Exit Perch", L"Asks first if a timer runs", false, true)};
}
void notchSettings(Screen& s) {
    int i = 0; for (auto name : {L"General", L"Notch", L"Reminders", L"Dock", L"Your data", L"About"}) { s.tabs.push_back(s.all().tab(Screen::Tab + i, name, i == 1, i == 0)); ++i; }
    s.columns = 5; i = 200;
    struct Row { Icon icon; const wchar_t* name; bool on; };
    for (auto& r : {Row{Icon::Window, L"Stay on screen", true}, Row{Icon::FollowScreen, L"Follow screen", true}, Row{Icon::NotchMedia, L"Now playing", true}, Row{Icon::NotchLyrics, L"Lyrics", false},
        Row{Icon::NotchPrayer, L"Next prayer", false}, Row{Icon::Ramadan, L"Ramadan", true}, Row{Icon::NotchWeather, L"Weather", false}, Row{Icon::NotchSystem, L"System use", false},
        Row{Icon::NotchBird, L"Perch bird", false}, Row{Icon::MuteMic, L"Mic dot", false}}) s.cards.push_back(s.all().toggle(i++, r.icon, r.name, r.on));
}
void day(Screen& s) {
    s.tiles = true; s.columns = 6; s.tabsAt = compact::categoryStart; int i = 0;
    struct Row { Icon icon; const wchar_t* name; };
    for (auto& r : {Row{Icon::Task, L"Tasks"}, Row{Icon::Clock, L"Day"}, Row{Icon::Prayer, L"Prayer"}, Row{Icon::Folder, L"Files"}, Row{Icon::Window, L"PC"}, Row{Icon::Settings, L"Settings"}}) {
        s.tabs.push_back(s.all().category(Screen::Tab + i, r.icon, r.name, i == 1, i == 0)); ++i;
    }
    auto& p = s.all();
    s.cards = {p.tile(200, Icon::Focus, L"Focus", L"24:59 left", true), p.tile(201, Icon::Hourglass, L"Timers", L"Tea 03:12", true), p.tile(202, Icon::Stopwatch, L"Stopwatch", L"02:14", true),
        p.tile(203, Icon::Calendar, L"Calendar", L"Wed 23 Dec"), p.tile(204, Icon::Cloud, L"Weather", L"19\u00B0 Cairo"), p.tile(205, Icon::Water, L"Water", L"3 of 8")};
}
void focus(Screen& s) {
    s.tabsAt = 93; int i = 0; for (auto name : {L"Focus", L"Timers", L"Stopwatch", L"Calendar", L"Weather", L"Water"}) { s.tabs.push_back(s.all().tab(Screen::Tab + i, name, i == 0, i == 0)); ++i; }
    auto& p = s.all(); s.ring = p.ring(Screen::Ring, Icon::Focus, L"Focus time left"); p.progress(s.ring, .62);
    s.track = p.track(Screen::Track, L"More"); p.scroll(s.track, 9, 3, 0);
    s.columns = 6; s.cards = {p.action(200, L"", ui::Parts::Look::Quiet), p.action(201, L"Pause", ui::Parts::Look::Primary), p.action(202, L"Skip", ui::Parts::Look::Secondary),
        p.action(203, L"End", ui::Parts::Look::Quiet), p.action(204, L"Delete", ui::Parts::Look::Danger)};
    ShowWindow(s.cards[0], SW_HIDE);
}

class Host {
public:
    HWND window;
    Host() {
        WNDCLASSW wc{}; wc.lpfnWndProc = DefWindowProcW; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"Perch.PartsHost"; RegisterClassW(&wc);
        window = CreateWindowExW(WS_EX_CONTROLPARENT, wc.lpszClassName, L"", WS_POPUP, 0, 0, 1600, 400, nullptr, nullptr, wc.hInstance, nullptr);
    }
    ~Host() { DestroyWindow(window); }
};
void open(Screen& s, HWND parent, void (*make)(Screen&), const ui::Palette& palette, int dpi) {
    s.make = make; s.home = make == day; s.show(parent);
    SetWindowPos(s.handle(), nullptr, 0, 0, MulDiv(720, dpi, 96), MulDiv(140, dpi, 96), SWP_NOZORDER | SWP_SHOWWINDOW);
    s.look(palette, dpi);
}

void colors() {
    ui::appearance() = 1; ui::Palette day; day.update(); ui::appearance() = 2; ui::Palette night; night.update();
    if (night.highContrast) { std::cout << "Windows high contrast is on: palette values skipped.\n"; return; }
    struct Row { const char* name; COLORREF ui::Palette::* role; const char* dark; const char* light; };
    for (auto& r : {Row{"canvas", &ui::Palette::canvas, "#101719", "#F4F7F6"}, Row{"field", &ui::Palette::field, "#1E282B", "#E6ECEA"}, Row{"raised", &ui::Palette::raised, "#2B373B", "#D9E2DF"},
        Row{"text", &ui::Palette::text, "#F4F7F6", "#17211F"}, Row{"muted", &ui::Palette::muted, "#AAB8B8", "#55656A"}, Row{"accent", &ui::Palette::accent, "#80E5C5", "#156E58"},
        Row{"on-accent", &ui::Palette::accentText, "#101719", "#FFFFFF"}, Row{"selected", &ui::Palette::selected, "#1C3631", "#D3EDE4"}, Row{"divider", &ui::Palette::divider, "#344043", "#C6D1CE"},
        Row{"important", &ui::Palette::important, "#FFC66C", "#8A550B"}, Row{"danger", &ui::Palette::danger, "#FF9B92", "#A33232"}, Row{"danger-field", &ui::Palette::dangerField, "#3A2423", "#F7E1DF"}})
        expect(hex(night.*r.role) == r.dark && hex(day.*r.role) == r.light, std::string("the design's color: ") + r.name);
    for (auto* p : {&day, &night}) {
        std::string theme = p->dark ? " in dark" : " in light";
        for (COLORREF back : {p->canvas, p->field, p->selected}) for (COLORREF fore : {p->text, p->muted, p->accent})
            expect(contrast(fore, back) >= 4.5, "readable: " + hex(fore) + " on " + hex(back) + theme);
        expect(contrast(p->text, p->raised) >= 4.5 && contrast(p->accentText, p->accent) >= 4.5 && contrast(p->accentText, p->accentHover) >= 4.5 && contrast(p->accentText, p->accentPressed) >= 4.5, "readable buttons" + theme);
        expect(contrast(p->danger, p->canvas) >= 4.5 && contrast(p->danger, p->dangerField) >= 4.5 && contrast(p->important, p->importantField) >= 4.5, "readable warnings" + theme);
    }    // Glass: neutral panes, lighter than the glass, with the brand's green kept, and text readable on every pane and on
    // the glass itself, even over a white window, where the shade leaves the most light.
    ui::Palette glass; glass.useGlass();
    expect(glass.accent == night.accent && glass.accentText == night.accentText, "glass keeps Perch's green");
    int over = 255 * (255 - glassShade) / 255; COLORREF white = RGB(over, over, over), black = RGB(0, 0, 0);
    for (COLORREF back : {glass.field, glass.raised, glass.selected, white, black}) for (COLORREF fore : {glass.text, glass.muted, glass.accent})
        expect(contrast(fore, back) >= 4.5, "readable on glass: " + hex(fore) + " on " + hex(back));
    expect(contrast(glass.accentText, glass.accent) >= 4.5 && contrast(glass.disabledText, glass.field) >= 3, "readable buttons and quiet labels on glass");
    expect(light(glass.field) > light(glass.canvas) && light(glass.raised) > light(glass.field) && light(glass.edge) > light(glass.raised), "panes are lighter than the glass, and their edges lighter still");
    auto gray = [](COLORREF c) { return std::abs(GetRValue(c) - GetGValue(c)) <= 6 && std::abs(GetGValue(c) - GetBValue(c)) <= 6; };
    expect(gray(glass.canvas) && gray(glass.field) && gray(glass.raised) && gray(glass.divider), "and they are neutral, so glass adds no color");
    for (COLORREF other : {glass.field, glass.raised, glass.text, glass.muted, glass.accent, glass.selected, glass.divider, glass.edge, glass.disabledText, glass.disabledSurface, glass.important, glass.danger, glass.dangerField, glass.importantField, glass.accentHover, glass.accentPressed})
        expect(other != glass.canvas, "the color glass lets through is used by nothing else: " + hex(other));
}
// Every screen in light, dark and high contrast colors at three scales: right colors, nothing cut off or overlapping.
void looks(HWND host, const std::wstring& folder) {
    ui::Palette dark, bright, system, glass; dark.useDark(); system.useSystem(); glass.useGlass(); glass.glass = true;
    struct Theme { const wchar_t* name; const ui::Palette* colors; };
    struct Page { const wchar_t* name; void (*make)(Screen&); };
    int number = 0;
    for (auto& page : {Page{L"settings", settings}, Page{L"notch", notchSettings}, Page{L"day", day}, Page{L"focus", focus}})
        for (auto& theme : {Theme{L"dark", &dark}, Theme{L"light", &bright}, Theme{L"contrast", &system}, Theme{L"glass", &glass}}) for (int dpi : {96, 144, 192}) {
            auto name = L"Perch.PartsScreen" + std::to_wstring(number++); Screen s(name.c_str());
            open(s, host, page.make, *theme.colors, dpi);
            Picture shot(MulDiv(720, dpi, 96), MulDiv(140, dpi, 96)); draw(s.handle(), shot, theme.colors->canvas);
            if (!folder.empty()) shot.save(folder + L"\\" + page.name + L"-" + theme.name + L"-" + std::to_wstring(dpi) + L".png");
            auto at = [&](HWND c, int x, int y) { RECT r = bounds(c); return shot.at(r.left + MulDiv(x, dpi, 96), r.top + MulDiv(y, dpi, 96)); };
            const auto& p = *theme.colors; std::string where = " (" + toUtf8(page.name) + ", " + toUtf8(theme.name) + ", " + std::to_string(dpi) + ")";
            expect(at(s.collapse, 2, 18) == p.canvas, "an icon button has no box at rest" + where);
            for (HWND tab : s.tabs) expect(at(tab, 5, 16) == (ui::Parts::on(tab) ? p.selected : p.canvas), "only the chosen tab is filled" + where);
            if (page.make == settings || page.make == notchSettings) for (HWND c : s.cards) expect(at(c, 5, 22) == (ui::Parts::on(c) ? p.selected : p.highContrast ? p.canvas : p.field), "cards that are on stand out" + where);
            if (page.make == settings && !p.highContrast) {
                RECT r = bounds(s.cards[3]); int right = MulDiv(r.right - r.left, 96, dpi);
                expect(at(s.cards[3], right - 46 + 8, 22) == p.accent && at(s.cards[3], right - 46 + 24, 22) == p.accentText, "the switch is on" + where);
            }
            if (page.make == day) for (HWND c : s.cards) expect(at(c, 5, 48) == (p.highContrast ? p.canvas : p.field), "tiles use the field color" + where);
            if (page.make == focus) {
                expect(at(s.cards[1], 5, 18) == p.accent, "the main button is in the accent color" + where);
                expect(at(s.ring, 67, 35) == p.accent, "the ring shows progress on the right: " + hex(at(s.ring, 67, 35)) + where);
                expect(at(s.ring, 3, 35) != p.accent, "and none where time has not reached" + where);
                expect(at(s.track, 6, 10) != at(s.track, 6, 80), "the track shows where the page is" + where);
            }
            RECT all{}; GetClientRect(s.handle(), &all); std::vector<RECT> placed;
            for (HWND c = GetWindow(s.handle(), GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
                if (!(GetWindowLongPtrW(c, GWL_STYLE) & WS_VISIBLE) || c == s.track) continue; RECT r = bounds(c), shared{};
                expect(r.left >= 0 && r.top >= 0 && r.right <= all.right + 1 && r.bottom <= all.bottom + 1, "inside the notch" + where);
                for (auto& other : placed) if (c != s.ring && !(s.ring && r.top > MulDiv(40, dpi, 96))) expect(!IntersectRect(&shared, &other, &r), "no overlap" + where);
                placed.push_back(r);
            }
        }
}
void behavior(HWND host) {
    ui::Palette dark; dark.useDark();
    Screen s(L"Perch.PartsUse"); open(s, host, settings, dark, 96); auto& p = s.all();
    std::wstring name;
    expect(role(s.tabs[0], name) == ROLE_SYSTEM_RADIOBUTTON && name == L"General", "a tab is a choice with a name");
    expect(role(s.cards[3], name) == ROLE_SYSTEM_CHECKBUTTON && name == L"Start with Windows", "a toggle is a checkbox");
    expect(role(s.cards[4], name) == ROLE_SYSTEM_PUSHBUTTON && name == L"Quick capture shortcut, Off", "a card is a button that says its state");
    expect(role(s.pin, name) == ROLE_SYSTEM_PUSHBUTTON && name == L"Keep open", "an icon button has a name");

    SendMessageW(s.cards[3], BM_CLICK, 0, 0);
    expect(!ui::Parts::on(s.cards[3]) && s.commands == std::vector<int>{203}, "a click turns a toggle off and says so once");
    s.commands.clear(); p.turn(s.cards[3], true);
    expect(ui::Parts::on(s.cards[3]) && s.commands.empty(), "setting it from code tells nobody");
    p.choose(s.tabs[3]);
    int chosen = 0; for (HWND tab : s.tabs) chosen += ui::Parts::on(tab);
    expect(chosen == 1 && ui::Parts::on(s.tabs[3]) && ui::Parts::on(s.cards[0]), "one tab is chosen, and other rows keep theirs");
    s.commands.clear(); SendMessageW(s.cards[1], BM_CLICK, 0, 0);
    expect(ui::Parts::on(s.cards[1]) && !ui::Parts::on(s.cards[0]) && ui::Parts::on(s.tabs[3]) && s.commands == std::vector<int>{201}, "clicking an option moves the choice in its row only");
    p.state(s.cards[4], L"Ctrl + Alt + Space"); expect(windowText(s.cards[4]) == L"Quick capture shortcut, Ctrl + Alt + Space", "a new state is read out too");
    s.commands.clear();
    for (UINT m : {WM_LBUTTONDOWN, WM_LBUTTONUP, WM_LBUTTONDBLCLK, WM_LBUTTONUP}) SendMessageW(s.cards[4], m, MK_LBUTTON, MAKELPARAM(20, 20));
    expect(s.commands == (std::vector<int>{204, 204}), "two quick clicks count as two");

    // Tab stops once in each row; arrow keys move inside it.
    HWND dialog = s.handle(); HWND stop = GetNextDlgTabItem(dialog, s.back, FALSE);
    expect(stop == s.tabs[3], "Tab goes to the chosen tab");
    expect(GetNextDlgTabItem(dialog, stop, FALSE) == s.cards[1], "then to the chosen option");
    expect(GetNextDlgTabItem(dialog, s.cards[1], FALSE) == s.cards[3], "then past the row");
    expect(GetNextDlgGroupItem(dialog, s.tabs[3], FALSE) == s.tabs[4] && GetNextDlgGroupItem(dialog, s.tabs[5], FALSE) == s.tabs[0], "arrow keys stay in the row of tabs");
    expect(GetNextDlgGroupItem(dialog, s.cards[2], FALSE) == s.cards[0], "arrow keys stay in the row of options");

    auto press = [&](WPARAM key) { MSG m{}; m.hwnd = GetFocus(); m.message = WM_KEYDOWN; m.wParam = key; m.lParam = 1; IsDialogMessageW(dialog, &m); };
    s.commands.clear(); SetFocus(s.tabs[3]); expect(GetFocus() == s.tabs[3], "a tab takes the keyboard");
    press(VK_RIGHT);
    expect(GetFocus() == s.tabs[4] && ui::Parts::on(s.tabs[4]) && !ui::Parts::on(s.tabs[3]) && s.commands == std::vector<int>{104}, "the right arrow opens the next tab once");
    press(VK_LEFT); expect(ui::Parts::on(s.tabs[3]) && s.commands == (std::vector<int>{104, 103}), "the left arrow goes back");
    SetFocus(s.tabs[1]); expect(ui::Parts::on(s.tabs[3]) && s.commands.size() == 2, "getting the keyboard alone chooses nothing"); SetFocus(s.tabs[3]);
    press(VK_TAB); expect(GetFocus() == s.cards[1] && ui::Parts::on(s.cards[1]) && s.commands.size() == 2, "Tab leaves the row and changes nothing");

    // A row that is too narrow keeps the chosen tab whole and cuts off the rest.
    s.room = 150; p.choose(s.tabs[5]); s.look(dark, 96);
    RECT last = bounds(s.tabs[5]); HRGN cut = CreateRectRgn(0, 0, 0, 0);
    expect(last.left >= s.tabsAt && last.right <= s.tabsAt + s.room && GetWindowRgn(s.tabs[5], cut) == ERROR, "the chosen tab stays in view");
    expect(GetWindowRgn(s.tabs[0], cut) == NULLREGION && IsWindowVisible(s.tabs[0]) == IsWindowVisible(s.tabs[5]), "a tab outside the row is cut off but still reachable");
    DeleteObject(cut);

    Screen f(L"Perch.PartsFocus"); open(f, host, focus, dark, 96);
    expect(role(f.ring, name) == ROLE_SYSTEM_PROGRESSBAR && name == L"Focus time left", "a ring is a progress bar that says what it measures");
    expect(role(f.track, name) == ROLE_SYSTEM_SCROLLBAR && name == L"More", "a track is a scroll bar with a name");
    expect(SendMessageW(f.ring, PBM_GETPOS, 0, 0) == 620, "with its value"); f.all().progress(f.ring, 7); expect(SendMessageW(f.ring, PBM_GETPOS, 0, 0) == 1000, "never above full");
    auto mouse = [&](UINT m, int y) { SendMessageW(f.track, m, MK_LBUTTON, MAKELPARAM(6, y)); };
    mouse(WM_LBUTTONDOWN, 85); mouse(WM_LBUTTONUP, 85); expect(f.positions.back() == 3, "a click below the thumb turns one page");
    mouse(WM_LBUTTONDOWN, 5); mouse(WM_LBUTTONUP, 5); expect(f.positions.back() == 0, "a click above it goes back");
    mouse(WM_LBUTTONDOWN, 5); mouse(WM_MOUSEMOVE, 300); expect(f.positions.back() == 6, "dragging reaches the end");
    mouse(WM_MOUSEMOVE, -50); expect(f.positions.back() == 0, "and the start"); mouse(WM_LBUTTONUP, 5);
    auto count = f.positions.size(); mouse(WM_MOUSEMOVE, 60); expect(f.positions.size() == count, "letting go ends the drag");
    f.all().scroll(f.track, 3, 3, 0); expect(!(GetWindowLongPtrW(f.track, GWL_STYLE) & WS_VISIBLE), "no track when everything fits");
    f.all().scroll(f.track, 4, 3, 1); expect((GetWindowLongPtrW(f.track, GWL_STYLE) & WS_VISIBLE) && IsWindowEnabled(f.track), "it comes back when it does not");
}
// Native controls that look like cards: a text field with a button inside, a drop-down list and a time.
void details(Screen& s) {
    auto& p = s.all(); int i = 0; s.tabs.push_back(p.tab(Screen::Tab + i, L"Details", true, true));
    s.cards = {p.field(200, L"Task", L"What needs doing?", 40, 40), p.value(201, Icon::Calendar, L"Date", L"None"), p.time(202, Icon::Clock, L"Time", L"None"),
        p.choice(203, Icon::Alarm, L"Remind me", {L"Never", L"At task time", L"One hour before"}, 1)};
}
void natives(HWND host) {
    ui::Palette dark; dark.useDark();
    for (int dpi : {96, 120, 144, 192}) {
        auto class_ = L"Perch.PartsNative" + std::to_wstring(dpi); Screen s(class_.c_str()); open(s, host, details, dark, dpi); auto where = " at " + std::to_string(dpi);
        for (HWND c : s.cards) {
            RECT r = bounds(c); int wanted = MulDiv(compact::rowHeight, dpi, 96), height = r.bottom - r.top;
            expect(std::abs(height - wanted) <= 1, "a detail is one row high, not " + std::to_string(height) + " of " + std::to_string(wanted) + ", id " + std::to_string(GetDlgCtrlID(c)) + where);
        }
        std::wstring name; expect(role(s.cards[3], name) == ROLE_SYSTEM_COMBOBOX && name == L"Remind me", "a list says what it is for" + where);
        role(s.cards[0], name); expect(name == L"Task", "and so does a field" + where);
        expect(SendMessageW(s.cards[3], CB_GETCURSEL, 0, 0) == 1, "a list keeps its choice" + where);
        RECT inner{}; GetClientRect(s.cards[0], &inner); expect(inner.bottom < MulDiv(24, dpi, 96), "one line of text, in the middle of its card" + where);
        RECT outer = bounds(s.cards[0]); POINT from{0, 0}; MapWindowPoints(s.cards[0], s.handle(), &from, 1);
        int left = from.x - outer.left, right = outer.right - from.x - inner.right, asked = MulDiv(14, dpi, 96), kept = MulDiv(54, dpi, 96);
        expect(std::abs(left - asked) <= 1 && std::abs(right - kept) <= 2, "the text leaves room for the button: " + std::to_string(left) + ", " + std::to_string(right) + " of " + std::to_string(kept) + where);
        // Over glass, text is smoothed in gray: ClearType's colored edges look blurred there. Back on a solid theme, ClearType returns.
        auto quality = [&] { LOGFONTW f{}; GetObjectW(reinterpret_cast<HFONT>(SendMessageW(s.cards[0], WM_GETFONT, 0, 0)), sizeof(f), &f); return f.lfQuality; };
        expect(quality() == CLEARTYPE_QUALITY, "a solid theme uses ClearType" + where);
        ui::Palette glass = dark; glass.glass = true; s.look(glass, dpi);
        expect(quality() == ANTIALIASED_QUALITY, "glass uses gray smoothing" + where);
        s.look(dark, dpi);
        expect(quality() == CLEARTYPE_QUALITY, "and ClearType comes back" + where);
    }
}
// Turning a card on fades it to the chosen color rather than jumping; a screen that first shows is drawn as it is.
void fading(HWND host) {
    ui::Palette dark; dark.useDark();
    Screen s(L"Perch.PartsFade"); open(s, host, notchSettings, dark, 96);
    HWND card = s.cards[3]; Picture shot(720, 140); // Lyrics, off
    auto inside = [&] { draw(s.handle(), shot, dark.canvas); RECT r = bounds(card); return shot.at(r.left + 5, r.top + 22); };
    auto pump = [](int ms) { auto until = GetTickCount64() + ms; MSG m{};
        while (GetTickCount64() < until) { while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } Sleep(5); } };
    expect(inside() == dark.field && ui::Parts::on(s.cards[0]), "a screen shows as it is at once");
    s.all().turn(card, true);
    if (ui::motionEnabled()) expect(inside() != dark.selected, "turned on, a card does not jump");
    pump(450); expect(inside() == dark.selected, "it settles on the chosen color");
    s.all().turn(card, false); if (ui::motionEnabled()) expect(inside() != dark.field, "turned off, it does not jump either"); // drawn at once, as a shown card is
    pump(450); expect(inside() == dark.field, "and goes back when turned off");
}
// Choosing another option in a row slides the mark across, over the ones between, rather than jumping. Presses grouped
// by a screen, such as the days of the calendar, do the same.
int picked = 0;
void presses(Screen& s) {
    s.columns = 3;
    for (int i = 0; i < 3; ++i) s.cards.push_back(s.all().press(200 + i, L"Day", [i](ui::Canvas& c) { c.card(i == picked, compact::rowRadius); }));
    s.all().group(s.cards);
}
void sliding(HWND host) {
    if (!ui::motionEnabled()) { std::cout << "Windows animations are off: sliding skipped.\n"; return; }
    ui::Palette dark; dark.useDark(); Picture shot(720, 140);
    auto pump = [](int ms) { auto until = GetTickCount64() + ms; MSG m{};
        while (GetTickCount64() < until) { while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } Sleep(2); } };
    struct Case { const wchar_t* name; void (*make)(Screen&); std::string what; };
    for (auto& test : {Case{L"Perch.PartsSlide", settings, "an option"}, Case{L"Perch.PartsSlideGroup", presses, "a grouped press"}}) {
        picked = 0; Screen s(test.name); open(s, host, test.make, dark, 96);
        auto inside = [&](int i) { draw(s.handle(), shot, dark.canvas); RECT r = bounds(s.cards[i]); return shot.at(r.left + 5, r.top + 22); };
        expect(inside(0) == dark.selected && inside(2) == dark.field, test.what + " starts chosen");
        if (test.make == settings) s.all().choose(s.cards[2]); else { picked = 2; for (HWND c : s.cards) s.all().redraw(c); }
        expect(inside(0) == dark.selected && inside(2) != dark.selected, test.what + ": the mark leaves from the old one");
        bool passed = false;
        for (int t = 0; t < 400 && !passed; t += 4) { pump(4); RECT r = bounds(s.cards[1]); draw(s.handle(), shot, dark.canvas); passed = shot.at((r.left + r.right) / 2, r.top + 4) == dark.selected; }
        expect(passed, test.what + ": the mark slides over the one between");
        pump(450);
        expect(inside(2) == dark.selected && inside(0) == dark.field && inside(1) == dark.field, test.what + ": it settles on the new one");
    }
}
// Over glass the notch passes the pointer on to the part under it: the deepest visible one, and nothing outside.
void pointing() {
    WNDCLASSW wc{}; wc.lpfnWndProc = DefWindowProcW; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"Perch.PartsPointing"; RegisterClassW(&wc);
    HWND top = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"", WS_POPUP | WS_VISIBLE, -4000, -4000, 300, 120, nullptr, nullptr, wc.hInstance, nullptr);
    HWND card = CreateWindowExW(0, wc.lpszClassName, L"", WS_CHILD | WS_VISIBLE, 20, 20, 120, 60, top, nullptr, wc.hInstance, nullptr);
    HWND button = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE, 10, 10, 40, 30, card, nullptr, wc.hInstance, nullptr);
    HWND hidden = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD, 180, 20, 60, 60, top, nullptr, wc.hInstance, nullptr);
    expect(ui::partAt(top, POINT{-4000 + 20 + 10 + 5, -4000 + 20 + 10 + 5}) == button, "the pointer reaches a button inside a card");
    expect(ui::partAt(top, POINT{-4000 + 20 + 100, -4000 + 20 + 50}) == card, "and the card around it");
    expect(ui::partAt(top, POINT{-4000 + 200, -4000 + 40}) == top, "a hidden part is passed over");
    expect(ui::partAt(top, POINT{-3000, -3000}) == nullptr, "nothing outside the window");
    expect(!ui::pointerStillOver(hidden), "a hidden part never keeps the pointer");
    // A field in front keeps a hole for the button behind it, as the notch's task box does.
    HWND add = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE, 255, 85, 30, 30, top, nullptr, wc.hInstance, nullptr);
    HWND field = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE, 150, 80, 140, 40, top, nullptr, wc.hInstance, nullptr);
    SetWindowPos(field, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    HRGN body = CreateRectRgn(0, 0, 140, 40), hole = CreateRectRgn(100, 0, 140, 40); CombineRgn(body, body, hole, RGN_DIFF); DeleteObject(hole); SetWindowRgn(field, body, FALSE);
    expect(ui::partAt(top, POINT{-4000 + 270, -4000 + 100}) == add, "through a field's hole to its button");
    expect(ui::partAt(top, POINT{-4000 + 180, -4000 + 100}) == field, "and the field itself around it");
    DestroyWindow(top);
}
void upkeep(HWND host) {
    ui::Palette dark; dark.useDark(); Picture shot(720, 140);
    auto round = [&] { Screen s(L"Perch.PartsUpkeep"); open(s, host, notchSettings, dark, 96); for (int dpi : {144, 96}) s.look(dark, dpi); draw(s.handle(), shot, dark.canvas);
        Screen d(L"Perch.PartsUpkeepDetails"); open(d, host, details, dark, 96); for (int dpi : {144, 96}) d.look(dark, dpi); };
    for (int i = 0; i < 3; ++i) round();
    DWORD gdi = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS), user = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
    for (int i = 0; i < 20; ++i) round();
    expect(GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS) <= gdi + 2 && GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS) <= user + 2, "opening and closing leaves nothing behind");
}
}
int wmain(int count, wchar_t** arguments) {
    CoInitialize(nullptr); INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_STANDARD_CLASSES}; InitCommonControlsEx(&controls);
    Gdiplus::GdiplusStartupInput input; ULONG_PTR token = 0; Gdiplus::GdiplusStartup(&token, &input, nullptr); int result = 0;
    try { Host host; colors(); looks(host.window, count > 1 ? arguments[1] : L""); behavior(host.window); natives(host.window); fading(host.window); sliding(host.window); pointing(); upkeep(host.window);
        std::cout << "PASS: " << checks << " compact part checks (colors, tabs, tiles, cards, switches, rings, tracks; light, dark and high contrast at three scales).\n"; }
    catch (const std::exception& error) { std::cerr << "FAIL after " << checks << ": " << error.what() << '\n'; result = 1; }
    Gdiplus::GdiplusShutdown(token); CoUninitialize(); return result;
}
