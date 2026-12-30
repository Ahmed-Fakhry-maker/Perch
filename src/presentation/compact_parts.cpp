#include "compact_parts.h"
#include <commctrl.h>
#include <initguid.h> // the accessibility names below are defined here
#include <oleacc.h>
#include <windowsx.h>

namespace dayapp { namespace ui {
namespace {
constexpr UINT_PTR subclassId = 47;
constexpr int ringSteps = 1000;
constexpr int switchWidth = 180; // a narrower card has no room for a switch beside its title; the color and "On" remain
// Exact edges, unlike ui::rounded, which leaves half a pixel for an outline.
void solid(HDC dc, float x, float y, float w, float h, float radius, COLORREF c) {
    if (w <= 0 || h <= 0) return;
    Gdiplus::Graphics g(dc); g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias); g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    float d = std::min(radius * 2, std::min(w, h));
    Gdiplus::GraphicsPath path;
    path.AddArc(x, y, d, d, 180, 90); path.AddArc(x + w - d, y, d, d, 270, 90);
    path.AddArc(x + w - d, y + h - d, d, d, 0, 90); path.AddArc(x, y + h - d, d, d, 90, 90); path.CloseFigure();
    Gdiplus::SolidBrush brush(color(c)); g.FillPath(&brush, &path);
}

// Screen readers do not read the window text of a progress bar or a scroll bar, so its name is given to them directly.
// Null text takes the name back, which Windows asks for before the window goes away.
void announce(HWND control, const wchar_t* text) {
    IAccPropServices* service = nullptr;
    if (FAILED(CoCreateInstance(CLSID_AccPropServices, nullptr, CLSCTX_INPROC_SERVER, IID_IAccPropServices, reinterpret_cast<void**>(&service)))) return;
    MSAAPROPID property = PROPID_ACC_NAME;
    if (text) service->SetHwndPropStr(control, static_cast<DWORD>(OBJID_CLIENT), CHILDID_SELF, property, text);
    else service->ClearHwndProps(control, static_cast<DWORD>(OBJID_CLIENT), CHILDID_SELF, &property, 1);
    service->Release();
}
bool showsFocus(HWND control) { return !(SendMessageW(control, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS); }
}

Parts::~Parts() {
    for (auto& entry : glides_) Motion::shared().stop(&entry.second);
    for (auto& entry : parts_) if (IsWindow(entry.first)) RemoveWindowSubclass(entry.first, procedure, subclassId);
    if (IsWindow(tips_)) DestroyWindow(tips_);
    for (HFONT f : {normal_, small_, smallStrong_, strong_, large_, huge_}) if (f) DeleteObject(f);
}
void Parts::attach(HWND parent, const Palette& palette, int dpi) {
    if (dpi != dpi_ || palette.glass != glassFonts_) for (HFONT* f : {&normal_, &small_, &smallStrong_, &strong_, &large_, &huge_}) if (*f) { DeleteObject(*f); *f = nullptr; }
    parent_ = parent; palette_ = palette; dpi_ = dpi; glassFonts_ = palette.glass;
    if (!parts_.empty()) makeFonts();
    for (auto& entry : parts_) { if (native(entry.second.kind)) dress(entry.first, entry.second); show(entry.first); }
}
// Made with the first part, so a panel without any costs nothing.
void Parts::makeFonts() {
    if (normal_) return;
    auto make = [&](int size, int weight) { return CreateFontW(-MulDiv(size, dpi_, 96), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, static_cast<DWORD>(textQuality(glassFonts_)), DEFAULT_PITCH, L"Segoe UI"); };
    normal_ = make(15, FW_NORMAL); small_ = make(13, FW_NORMAL); smallStrong_ = make(13, FW_SEMIBOLD);
}
HWND Parts::add(const wchar_t* kind, DWORD style, int id, Part part) {
    HWND control = CreateWindowExW(0, kind, L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | style, 0, 0, 0, 0, parent_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr), nullptr);
    if (!control) throw std::runtime_error("Could not create a control in the notch.");
    SetWindowTheme(control, L"", L""); // themed controls animate their own look between states
    makeFonts(); parts_[control] = part;
    SetWindowSubclass(control, procedure, subclassId, reinterpret_cast<DWORD_PTR>(this));
    // Otherwise a choice clicks itself when it gets the keyboard, and an arrow key counts twice.
    if (part.kind == Kind::Tab || part.kind == Kind::Category || part.kind == Kind::Option) SendMessageW(control, BM_SETDONTCLICK, TRUE, 0);
    name(control, part);
    if (native(part.kind) || part.kind == Kind::Slider) SetPropW(control, L"Perch.Part", reinterpret_cast<HANDLE>(1));
    if (native(part.kind)) dress(control, parts_[control]);
    return control;
}
// A group of choices ends at the next control with WS_GROUP, so every other part starts a group.
constexpr DWORD push = WS_TABSTOP | WS_GROUP | BS_OWNERDRAW, tick = WS_TABSTOP | WS_GROUP | BS_AUTOCHECKBOX;
static DWORD choiceStyle(bool first) { return BS_AUTORADIOBUTTON | (first ? WS_GROUP | WS_TABSTOP : 0); }
HWND Parts::tab(int id, const std::wstring& text, bool chosen, bool first) {
    HWND c = add(L"BUTTON", choiceStyle(first), id, {Kind::Tab, Icon::Check, text, L"", false, false, false, false, Look::Quiet, -1, 0});
    if (chosen) choose(c); return c;
}
HWND Parts::category(int id, Icon icon, const std::wstring& text, bool chosen, bool first) {
    HWND c = add(L"BUTTON", choiceStyle(first), id, {Kind::Category, icon, text, L"", false, false, false, false, Look::Quiet, -1, 0});
    if (chosen) choose(c); return c;
}
HWND Parts::option(int id, Icon icon, const std::wstring& text, bool chosen, bool first, const std::wstring& line) {
    HWND c = add(L"BUTTON", choiceStyle(first), id, {Kind::Option, icon, text, line, false, false, false, false, Look::Quiet, -1, 0});
    if (chosen) choose(c); return c;
}
HWND Parts::tile(int id, Icon icon, const std::wstring& text, const std::wstring& line, bool active) {
    return add(L"BUTTON", push, id, {Kind::Tile, icon, text, line, active, false, false, false, Look::Secondary, -1, 0});
}
HWND Parts::toggle(int id, Icon icon, const std::wstring& text, bool turnedOn) {
    HWND c = add(L"BUTTON", tick, id, {Kind::Toggle, icon, text, L"", false, false, false, false, Look::Secondary, -1, 0});
    turn(c, turnedOn); return c;
}
HWND Parts::card(int id, Icon icon, const std::wstring& text, const std::wstring& line, bool arrow, bool danger) {
    return add(L"BUTTON", push, id, {Kind::Card, icon, text, line, false, arrow, danger, false, Look::Secondary, -1, 0});
}
HWND Parts::action(int id, const std::wstring& text, Look look, bool onCard) {
    return add(L"BUTTON", push, id, {Kind::Action, Icon::Check, text, L"", false, false, look == Look::Danger, onCard, look, -1, 0});
}
HWND Parts::row(int id, Icon icon, const std::wstring& text, const std::wstring& line) {
    return add(L"BUTTON", push, id, {Kind::Row, icon, text, line, false, false, false, false, Look::Secondary, -1, 0});
}
HWND Parts::value(int id, Icon icon, const std::wstring& text, const std::wstring& line) {
    return add(L"BUTTON", push, id, {Kind::Value, icon, text, line, false, false, false, false, Look::Secondary, -1, 0});
}
HWND Parts::choice(int id, Icon icon, const std::wstring& text, const std::vector<std::wstring>& items, int selected, bool setting) {
    HWND c = add(L"COMBOBOX", WS_TABSTOP | WS_GROUP | WS_VSCROLL | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS, id, {Kind::Choice, icon, text, L"", false, setting, false, false, Look::Secondary, -1, 0});
    int widest = 0;
    for (const auto& item : items) { SendMessageW(c, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item.c_str())); widest = std::max(widest, textWidth(item, small_)); }
    SendMessageW(c, CB_SETDROPPEDWIDTH, at(widest + 32), 0);
    if (selected >= 0) SendMessageW(c, CB_SETCURSEL, selected, 0);
    return c;
}
HWND Parts::time(int id, Icon icon, const std::wstring& text, const std::wstring& none, bool setting) {
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_DATE_CLASSES}; InitCommonControlsEx(&controls);
    HWND c = add(DATETIMEPICK_CLASSW, WS_TABSTOP | WS_GROUP | DTS_TIMEFORMAT | DTS_UPDOWN, id, {Kind::Time, icon, text, none, false, setting, false, false, Look::Secondary, -1, 0});
    SendMessageA(c, DTM_FIRST + 5 /* DTM_SETFORMATA, exact on every Windows language */, 0, reinterpret_cast<LPARAM>("HH:mm"));
    return c;
}
HWND Parts::field(int id, const std::wstring& text, const std::wstring& hint, int limit, int reserve) {
    HWND c = add(L"EDIT", WS_TABSTOP | WS_GROUP | ES_AUTOHSCROLL, id, {Kind::Field, Icon::Check, text, hint, false, false, false, false, Look::Secondary, -1, reserve});
    SendMessageW(c, EM_LIMITTEXT, limit, 0);
    return c;
}
HWND Parts::number(int id, const std::wstring& text, const std::wstring& unit) {
    HWND c = add(L"EDIT", WS_TABSTOP | WS_GROUP | ES_AUTOHSCROLL | ES_NUMBER | ES_CENTER, id, {Kind::Number, Icon::Check, text, unit, false, false, false, false, Look::Secondary, -1, 0});
    SendMessageW(c, EM_LIMITTEXT, 3, 0);
    return c;
}
HWND Parts::slider(int id, const std::wstring& text, int most) {
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_BAR_CLASSES}; InitCommonControlsEx(&controls);
    HWND c = add(TRACKBAR_CLASSW, WS_TABSTOP | WS_GROUP | TBS_NOTICKS | TBS_FIXEDLENGTH, id, {Kind::Slider, Icon::Check, text, L"", false, false, false, true, Look::Secondary, -1, 0});
    SendMessageW(c, TBM_SETRANGE, FALSE, MAKELPARAM(0, most)); SendMessageW(c, TBM_SETPAGESIZE, 0, 10);
    return c;
}
HWND Parts::picture(const std::wstring& text, Painter painter) {
    HWND c = add(L"STATIC", SS_OWNERDRAW, 0, {Kind::Picture, Icon::Check, text, L"", false, false, false, false, Look::Secondary, -1, 0});
    painters_[c] = std::move(painter); SetWindowPos(c, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    return c;
}
HWND Parts::press(int id, const std::wstring& text, Painter painter, bool onCard) {
    HWND c = add(L"BUTTON", push, id, {Kind::Press, Icon::Check, text, L"", false, false, false, onCard, Look::Secondary, -1, 0});
    painters_[c] = std::move(painter); return c;
}
// The font and sizes a native control needs to fit its card. Windows asks again for the frame, which holds the card.
void Parts::dress(HWND control, Part& part) {
    makeFonts();
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(part.kind == Kind::Field ? normal_ : part.kind == Kind::Number ? font(Type::Huge) : small_), FALSE);
    if (part.kind == Kind::Choice) {
        SendMessageW(control, CB_SETITEMHEIGHT, 0, at(28));
        SendMessageW(control, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), at(compact::rowHeight) - 6);
        RECT r{}; GetWindowRect(control, &r); int extra = r.bottom - r.top - at(compact::rowHeight); // borders differ between themes
        if (extra) SendMessageW(control, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), at(compact::rowHeight) - 6 - extra);
        COMBOBOXINFO info{}; info.cbSize = sizeof(info);
        if (GetComboBoxInfo(control, &info) && info.hwndList) themeScroll(info.hwndList, palette_);
    } else {
        if (part.kind == Kind::Time) { // the arrow keys do what its small buttons do
            if (HWND steps = FindWindowExW(control, nullptr, UPDOWN_CLASSW, nullptr)) ShowWindow(steps, SW_HIDE);
        } else SendMessageW(control, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);
        SetWindowPos(control, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
}
void Parts::wrong(HWND control, bool on) {
    auto found = parts_.find(control);
    if (found != parts_.end() && found->second.danger != on) { found->second.danger = on; show(control); }
}
void Parts::tip(HWND control, const std::wstring& text) {
    if (!tips_) {
        if (text.empty()) return;
        tips_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, 0, 0, 0, 0, parent_, nullptr, nullptr, nullptr);
        SendMessageW(tips_, TTM_SETMAXTIPWIDTH, 0, at(320));
    }
    TOOLINFOW tool{}; tool.cbSize = sizeof(tool); tool.uFlags = TTF_IDISHWND | TTF_SUBCLASS; tool.hwnd = parent_; tool.uId = reinterpret_cast<UINT_PTR>(control);
    SendMessageW(tips_, TTM_DELTOOLW, 0, reinterpret_cast<LPARAM>(&tool));
    if (text.empty()) return;
    tool.lpszText = const_cast<wchar_t*>(text.c_str()); SendMessageW(tips_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tool));
}
HWND Parts::headerButton(int id, Icon icon, const std::wstring& text, bool onCard, bool filled) {
    return add(L"BUTTON", push, id, {Kind::Header, icon, text, L"", false, filled, false, onCard, Look::Quiet, -1, 0});
}
HWND Parts::ring(int id, Icon icon, const std::wstring& text, bool onCard) {
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_PROGRESS_CLASS}; InitCommonControlsEx(&controls);
    HWND c = add(PROGRESS_CLASSW, 0, id, {Kind::Ring, icon, text, L"", false, false, false, onCard, Look::Primary, -1, 0});
    // Windows adds a thin frame of its own.
    SetWindowLongPtrW(c, GWL_EXSTYLE, GetWindowLongPtrW(c, GWL_EXSTYLE) & ~static_cast<LONG_PTR>(WS_EX_STATICEDGE | WS_EX_CLIENTEDGE));
    SetWindowLongPtrW(c, GWL_STYLE, GetWindowLongPtrW(c, GWL_STYLE) & ~static_cast<LONG_PTR>(WS_BORDER));
    SetWindowPos(c, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    SendMessageW(c, PBM_SETRANGE32, 0, ringSteps); return c;
}
HWND Parts::track(int id, const std::wstring& text) {
    return add(L"SCROLLBAR", SBS_VERT, id, {Kind::Track, Icon::Check, text, L"", false, false, false, false, Look::Quiet, -1, 0});
}

void Parts::name(HWND control, const Part& part) {
    if (native(part.kind)) { announce(control, part.title.c_str()); return; } // its text is its value
    auto text = part.state.empty() || part.kind == Kind::Toggle ? part.title : part.title + L", " + part.state;
    if (windowText(control) == text) return;
    SetWindowTextW(control, text.c_str());
    if (part.kind == Kind::Ring || part.kind == Kind::Track || part.kind == Kind::Slider) announce(control, text.c_str());
}
void Parts::state(HWND control, const std::wstring& text, bool active) {
    auto found = parts_.find(control);
    if (found == parts_.end() || (found->second.state == text && found->second.active == active)) return;
    found->second.state = text; found->second.active = active; name(control, found->second); show(control);
}
void Parts::title(HWND control, const std::wstring& text) {
    auto found = parts_.find(control);
    if (found == parts_.end() || found->second.title == text) return;
    found->second.title = text; name(control, found->second); show(control);
}
void Parts::onChosen(HWND control, bool on) {
    auto found = parts_.find(control);
    if (found != parts_.end() && found->second.onChosen != on) { found->second.onChosen = on; show(control); }
}
void Parts::picture(HWND control, Icon icon) {
    auto found = parts_.find(control);
    if (found == parts_.end() || found->second.icon == icon) return;
    found->second.icon = icon; show(control);
}
void Parts::chooseNone(const std::vector<HWND>& row) {
    for (HWND c : row) SendMessageW(c, BM_SETCHECK, BST_UNCHECKED, 0);
    if (!row.empty()) SetWindowLongPtrW(row[0], GWL_STYLE, GetWindowLongPtrW(row[0], GWL_STYLE) | WS_TABSTOP);
}
void Parts::turn(HWND toggle, bool turnedOn) { if (on(toggle) != turnedOn) SendMessageW(toggle, BM_SETCHECK, turnedOn ? BST_CHECKED : BST_UNCHECKED, 0); }
void Parts::choose(HWND chosen) {
    // From the start of the row to the next group, in the order the controls were made.
    HWND first = chosen;
    while (first && !(GetWindowLongPtrW(first, GWL_STYLE) & WS_GROUP)) first = GetWindow(first, GW_HWNDPREV);
    for (HWND c = first ? first : chosen; c && (c == first || !(GetWindowLongPtrW(c, GWL_STYLE) & WS_GROUP)); c = GetWindow(c, GW_HWNDNEXT)) {
        if (!parts_.count(c)) continue;
        SendMessageW(c, BM_SETCHECK, c == chosen ? BST_CHECKED : BST_UNCHECKED, 0);
        // Tab stops at the chosen one; the arrow keys do the rest.
        auto style = GetWindowLongPtrW(c, GWL_STYLE);
        SetWindowLongPtrW(c, GWL_STYLE, c == chosen ? style | WS_TABSTOP : style & ~static_cast<LONG_PTR>(WS_TABSTOP));
    }
}
void Parts::progress(HWND ring, double share) {
    int next = static_cast<int>(std::max(0., std::min(1., share)) * ringSteps + .5);
    if (static_cast<int>(SendMessageW(ring, PBM_GETPOS, 0, 0)) == next) return;
    SendMessageW(ring, PBM_SETPOS, next, 0); show(ring);
}
void Parts::scroll(HWND track, int total, int page, int position) {
    SCROLLINFO info{}; info.cbSize = sizeof(info); info.fMask = SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL;
    info.nMax = std::max(0, total - 1); info.nPage = static_cast<UINT>(std::max(1, page)); info.nPos = position;
    SetScrollInfo(track, SB_CTL, &info, FALSE);
    ShowWindow(track, total > page ? SW_SHOWNA : SW_HIDE); show(track);
}
int Parts::scrolled(HWND track, WPARAM request) {
    SCROLLINFO info{}; info.cbSize = sizeof(info); info.fMask = SIF_ALL; GetScrollInfo(track, SB_CTL, &info);
    int page = static_cast<int>(info.nPage), last = std::max(0, info.nMax + 1 - page), next = info.nPos;
    switch (LOWORD(request)) {
    case SB_LINEUP: --next; break; case SB_LINEDOWN: ++next; break;
    case SB_PAGEUP: next -= page; break; case SB_PAGEDOWN: next += page; break;
    case SB_TOP: next = 0; break; case SB_BOTTOM: next = last; break;
    case SB_THUMBTRACK: case SB_THUMBPOSITION: next = HIWORD(request); break;
    }
    return std::max(0, std::min(next, last));
}
int Parts::textWidth(const std::wstring& text, HFONT font) const {
    HDC dc = GetDC(nullptr); auto old = SelectObject(dc, font); SIZE size{};
    GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
    SelectObject(dc, old); ReleaseDC(nullptr, dc);
    return static_cast<int>(std::ceil(size.cx * 96. / dpi_));
}
std::vector<compact::Span> Parts::tabRow(const std::vector<HWND>& tabs, int x, int available, int& offset) {
    std::vector<int> widths; int chosen = -1; bool category = false;
    for (HWND tab : tabs) {
        auto& part = parts_.at(tab); bool selected = on(tab);
        if (selected) chosen = static_cast<int>(widths.size());
        category = part.kind == Kind::Category;
        widths.push_back(textWidth(part.title, selected ? smallStrong_ : small_));
    }
    auto row = compact::tabs(widths, x, available, chosen, offset, category); offset = row.offset;
    for (size_t i = 0; i < tabs.size(); ++i) {
        auto& item = row.items[i]; int left = std::max(0, x - item.x), right = std::min(item.width, x + available - item.x);
        // A tab outside the row keeps its place for the arrow keys, so it is cut off and not hidden.
        bool whole = left == 0 && right == item.width;
        SetWindowRgn(tabs[i], whole ? nullptr : CreateRectRgn(at(left), 0, std::max(at(left), at(right)), at(compact::tabHeight)), TRUE);
    }
    return row.items;
}

void Parts::show(HWND control, bool now) const { RedrawWindow(control, nullptr, nullptr, RDW_INVALIDATE | RDW_NOERASE | RDW_FRAME | (now ? RDW_UPDATENOW : 0)); }
void Parts::write(HDC dc, const std::wstring& text, double x, double y, int right, HFONT font, COLORREF c) const {
    TEXTMETRICW metrics{}; auto old = SelectObject(dc, font); GetTextMetricsW(dc, &metrics); SelectObject(dc, old);
    RECT r{at(x), at(y), right, at(y) + metrics.tmHeight};
    if (r.right > r.left) label(dc, text, r, font, c, startsRightToLeft(text) ? DT_RTLREADING : DT_LEFT);
}
namespace {
constexpr double glideLength = 260, glideGrace = 250; // ms; a choice made within the grace of letting go of another slides from it
RECT placeOf(HWND control) { RECT r{}; GetWindowRect(control, &r); MapWindowPoints(nullptr, GetParent(control), reinterpret_cast<POINT*>(&r), 2); return r; }
bool noArea(const RECT& r) { return r.right <= r.left || r.bottom <= r.top; }
}
void Parts::group(const std::vector<HWND>& presses) {
    if (presses.empty()) return;
    for (HWND c : presses) groups_[c] = presses.front();
}
HWND Parts::rowOf(HWND control) const {
    auto grouped = groups_.find(control);
    if (grouped != groups_.end()) return grouped->second;
    auto found = parts_.find(control);
    if (found == parts_.end() || (found->second.kind != Kind::Tab && found->second.kind != Kind::Category && found->second.kind != Kind::Option)) return nullptr;
    HWND first = control; // as choose() finds the row
    while (first && !(GetWindowLongPtrW(first, GWL_STYLE) & WS_GROUP)) first = GetWindow(first, GW_HWNDPREV);
    return first ? first : control;
}
std::vector<HWND> Parts::members(HWND first) const {
    std::vector<HWND> result;
    for (auto& entry : groups_) if (entry.second == first) result.push_back(entry.first);
    if (!result.empty()) return result;
    for (HWND c = first; c && (c == first || !(GetWindowLongPtrW(c, GWL_STYLE) & WS_GROUP)); c = GetWindow(c, GW_HWNDNEXT))
        if (parts_.count(c)) result.push_back(c);
    return result;
}
RECT Parts::mark(const Glide& glide) const {
    RECT to = placeOf(glide.to); double t = easeOut((motionTime() - glide.start) / glideLength);
    auto mix = [t](LONG a, LONG b) { return static_cast<LONG>(std::lround(a + (b - a) * t)); };
    return {mix(glide.from.left, to.left), mix(glide.from.top, to.top), mix(glide.from.right, to.right), mix(glide.from.bottom, to.bottom)};
}
void Parts::slide(HWND first, HWND from, HWND to) const {
    auto& glide = glides_[first];
    RECT start = glide.running ? mark(glide) : placeOf(from), end = placeOf(to); // a mark already moving turns from where it is
    if (noArea(start) || noArea(end) || EqualRect(&start, &end)) return;
    glide.from = start; glide.to = to; glide.start = motionTime(); glide.running = true; glide.members = members(first);
    // The fade of each end gives way to the mark.
    chosenNow_[from] = false; chosen_.place(from, false); chosenNow_[to] = true; chosen_.place(to, true);
    Motion::shared().run(&glide, [this, first] {
        auto found = glides_.find(first); if (found == glides_.end()) return false;
        auto& g = found->second; bool done = !IsWindow(g.to) || motionTime() - g.start >= glideLength;
        if (done) g.running = false;
        for (HWND m : g.members) if (IsWindow(m)) show(m);
        return !done;
    });
}
Parts::Shown Parts::shown(HWND control, bool chosen) const {
    Shown result{chosen ? 1. : 0., false, {}};
    if (!control) return result;
    HWND first = rowOf(control);
    auto known = chosenNow_.find(control);
    bool fresh = known == chosenNow_.end() || palette_.highContrast, changed = !fresh && known->second != chosen;
    chosenNow_[control] = chosen;
    if (fresh) chosen_.place(control, chosen); // as it first shows
    else if (changed) chosen_.set(control, chosen);
    if (first) {
        auto& glide = glides_[first];
        double now = preciseNow();
        if (chosen && changed && glide.last && glide.last != control && IsWindow(glide.last) && (GetWindowLongPtrW(glide.last, GWL_STYLE) & WS_VISIBLE) && motionEnabled() && !palette_.highContrast) {
            auto other = chosenNow_.find(glide.last);
            bool stillChosen = other != chosenNow_.end() && other->second;
            if (stillChosen || now - glide.left < glideGrace) slide(first, glide.last, control);
        }
        if (chosen) { glide.last = control; glide.left = 1e18; }
        else if (changed && glide.last == control) glide.left = now;
        if (glide.running && !palette_.highContrast) {
            RECT moving = mark(glide), me = placeOf(control), both{};
            double area = static_cast<double>(me.right - me.left) * (me.bottom - me.top);
            result.sliding = true; result.mark = moving; OffsetRect(&result.mark, -me.left, -me.top);
            result.on = IntersectRect(&both, &moving, &me) && area > 0 ? (static_cast<double>(both.right - both.left) * (both.bottom - both.top)) / area : 0;
            return result;
        }
    }
    result.on = chosen_.value(control);
    return result;
}
void Parts::forget(HWND control) {
    chosen_.place(control, false); chosenNow_.erase(control); groups_.erase(control);
    for (auto it = glides_.begin(); it != glides_.end();) {
        auto& g = it->second;
        if (it->first == control || g.to == control) { Motion::shared().stop(&g); it = glides_.erase(it); continue; }
        if (g.last == control) g.last = nullptr;
        g.members.erase(std::remove(g.members.begin(), g.members.end(), control), g.members.end());
        ++it;
    }
}
void Parts::paint(HDC dc, HWND control, const Part& part, UINT itemState) {
    RECT r{}; GetClientRect(control, &r);
    const auto& p = palette_; bool contrast = p.highContrast;
    COLORREF base = contrast || !part.onCard ? p.canvas : part.onChosen ? p.selected : p.field;
    fill(dc, r, base);
    if (part.kind == Kind::Ring) { paintRing(dc, control, part, r); return; }
    if (part.kind == Kind::Track) { paintTrack(dc, control, r); return; }
    if (part.kind == Kind::Slider) { paintSlider(dc, control, r); return; }
    if (part.kind == Kind::Picture || part.kind == Kind::Press) {
        auto painter = painters_.find(control); if (painter == painters_.end()) return;
        bool enabled = !(itemState & ODS_DISABLED);
        Canvas canvas(*this, dc, p, static_cast<int>(r.right * 96. / dpi_ + .5), static_cast<int>(r.bottom * 96. / dpi_ + .5), !enabled || part.kind == Kind::Picture ? 0 : itemState & ODS_SELECTED ? 1 : hover_.value(control), enabled);
        canvas.control_ = control;
        painter->second(canvas);
        if ((itemState & ODS_FOCUS) && !(itemState & ODS_NOFOCUSRECT)) outlined(dc, r, px(canvas.radius_), p.accent, std::max(2.f, px(2)));
        return;
    }
    bool disabled = (itemState & ODS_DISABLED) != 0, pressed = (itemState & ODS_SELECTED) != 0, checked = (itemState & ODS_CHECKED) != 0;
    double heat = disabled ? 0 : pressed ? 1 : hover_.value(control);
    float w = static_cast<float>(r.right), h = static_cast<float>(r.bottom);
    bool primary = part.kind == Kind::Action && part.look == Look::Primary, star = part.kind == Kind::Header && part.icon == Icon::Star, held = (part.kind == Kind::Header || part.kind == Kind::Row) && part.active && !star;
    bool chosen = checked || held; // drawn on the selected color
    auto now = shown(control, chosen); // from 0 to 1 as it is chosen, and back as it is let go; in a row the mark slides across
    double on = now.on, fillOn = now.sliding ? 0 : on; // a sliding mark is drawn on its own, over the part
    bool strong = now.sliding ? checked : on >= .5;

    // The shape.
    int radius = part.kind == Kind::Tile ? compact::cardRadius : part.kind == Kind::Card || part.kind == Kind::Toggle || part.kind == Kind::Option || part.kind == Kind::Value || part.kind == Kind::Choice || part.kind == Kind::Time ? compact::rowRadius : compact::partRadius;
    bool filled = true; COLORREF back = base;
    switch (part.kind) {
    case Kind::Tab: case Kind::Category: case Kind::Header:
        back = blend(part.arrow ? blend(p.raised, p.text, .1 * heat) : blend(base, part.onCard ? p.raised : p.field, heat), p.selected, fillOn); filled = fillOn > 0 || part.arrow || heat > 0; break;
    case Kind::Action:
        back = part.look == Look::Primary ? (pressed ? p.accentPressed : blend(p.accent, p.accentHover, heat)) : part.look == Look::Secondary ? blend(p.raised, p.text, .1 * heat)
             : blend(base, part.look == Look::Danger ? p.dangerField : part.onCard ? p.raised : p.field, heat);
        if (disabled && part.look == Look::Primary) back = p.raised;
        filled = part.look == Look::Primary || part.look == Look::Secondary || heat > 0; break;
    default: back = blend(blend(p.field, p.raised, heat), blend(p.selected, p.accent, .12 * heat), fillOn); break;
    }
    if (contrast) { back = chosen || (primary && !disabled) ? p.selected : p.canvas; filled = true; }
    if (filled) solid(dc, 0, 0, w, h, px(radius), back);
    if (now.sliding && !contrast && !noArea(now.mark)) // the part of the moving mark that is over this one
        solid(dc, static_cast<float>(now.mark.left), static_cast<float>(now.mark.top), static_cast<float>(now.mark.right - now.mark.left), static_cast<float>(now.mark.bottom - now.mark.top), px(radius), p.selected);
    if (filled && p.glass && !(primary && !disabled)) glassEdge(dc, r, px(radius), std::max(1.f, px(1)));
    if (contrast && part.kind != Kind::Tab && part.kind != Kind::Category && part.kind != Kind::Header) outlined(dc, r, px(radius), p.edge, px(1));

    // Its colors. On the system's highlight color, everything uses the text color that belongs to it.
    bool onHighlight = contrast && (chosen || (primary && !disabled));
    COLORREF text = disabled ? p.disabledText : onHighlight ? p.accentText : p.text;
    COLORREF accent = disabled ? p.disabledText : onHighlight ? p.accentText : contrast ? p.text : p.accent;
    COLORREF muted = disabled ? p.disabledText : onHighlight ? p.accentText : p.muted;
    auto picture = [&](double x, double y, double size, COLORREF c) { icon(dc, part.icon, px(x), px(y), px(size), c); };
    int width = static_cast<int>(r.right * 96. / dpi_ + .5), height = static_cast<int>(r.bottom * 96. / dpi_ + .5);
    switch (part.kind) {
    case Kind::Tab: write(dc, part.title, compact::tabPadding, 7, r.right, strong ? smallStrong_ : small_, blend(muted, accent, on)); break;
    case Kind::Category:
        picture(10, 7, 18, blend(muted, accent, on));
        write(dc, part.title, compact::categoryText, 7, r.right, strong ? smallStrong_ : small_, blend(muted, accent, on)); break;
    case Kind::Row: {
        int right = r.right - at(12), line = part.state.empty() ? 0 : textWidth(part.state, small_);
        line = std::min(line, std::max(48, width - 38 - 24 - textWidth(part.title, small_))); // the name matters more than its state
        double top = height / 2. - 9; picture(10, top - 1, 20, accent);
        if (line) write(dc, part.state, std::max(38, width - 12 - line), top, right, small_, blend(muted, accent, on));
        write(dc, part.title, 38, top, line ? right - at(line + 12) : right, small_, text); break;
    }
    case Kind::Header:
        icon(dc, part.icon, px((width - compact::headerIcon) / 2.), px((height - compact::headerIcon) / 2.), px(compact::headerIcon),
            blend(part.arrow ? text : star && part.active && !disabled ? p.important : muted, accent, star ? 0 : on), star && part.active); break;
    case Kind::Value: case Kind::Choice: case Kind::Time: {
        auto line = part.kind == Kind::Choice ? windowText(control) : part.state; // a time draws its own value while it is enabled
        int left = part.arrow ? 42 : 38, right = r.right - at(part.arrow ? 34 : 6);
        picture(part.arrow ? 12 : 10, 12, 20, accent);
        write(dc, part.title, left, 5, right, small_, part.arrow ? text : muted);
        if (part.kind != Kind::Time || disabled) write(dc, line, left, 22, right, small_, part.arrow ? muted : text);
        if (part.arrow && part.kind != Kind::Time) arrow(dc, width, muted); // a time opens no list, so it has none
        break;
    }
    case Kind::Tile:
        picture(14, 14, 22, accent);
        write(dc, part.title, 14, 44, r.right - at(10), normal_, text);
        write(dc, part.state, 14, 67, r.right - at(10), small_, part.active ? accent : muted); break;
    case Kind::Action:
        label(dc, part.title, r, primary ? smallStrong_ : small_, disabled ? p.disabledText : contrast ? text : primary ? p.accentText
            : part.look == Look::Danger ? p.danger : part.look == Look::Quiet ? p.accent : p.text, DT_CENTER); break;
    default: {
        bool toggle = part.kind == Kind::Toggle, option = part.kind == Kind::Option;
        std::wstring line = toggle ? (checked ? L"On" : L"Off") : part.state;
        int right = r.right - at(8);
        picture(12, 12, 20, part.danger && !contrast && !disabled ? p.danger : toggle || option ? blend(muted, accent, on) : accent);
        if (toggle && width >= switchWidth) {
            double x = width - 46; right = at(x - 8);
            RECT track{at(x), at(12), at(x) + at(34), at(12) + at(20)};
            if (on > 0) solid(dc, px(x), px(12), px(34), px(20), px(10), blend(back, accent, on));
            if (on < 1) outlined(dc, track, px(10), blend(muted, accent, on), px(1.5));
            solid(dc, px(x + 4 + 14 * easeOut(on)), px(16), px(12), px(12), px(6), blend(muted, onHighlight ? p.accent : p.accentText, on)); // the knob slides across
        } else if (option && on > 0) { icon(dc, Icon::Check, px(width - 30), px(13), px(18), blend(back, accent, on)); right = at(width - 38); }
        else if (part.arrow) {
            arrow(dc, width, muted); right = at(width - 34);
        }
        if (line.empty()) write(dc, part.title, 42, 13, right, option && strong ? smallStrong_ : small_, option ? blend(text, accent, on) : text);
        else {
            write(dc, part.title, 42, 5, right, option && strong ? smallStrong_ : small_, option ? blend(text, accent, on) : text);
            write(dc, line, 42, 22, right, small_, blend(muted, accent, on));
        }
    }
    }
    if ((itemState & ODS_FOCUS) && !(itemState & ODS_NOFOCUSRECT)) {
        // On a solid accent button the ring moves inside, in the color of its text.
        RECT focus = r; int in = primary ? at(3) : 0; InflateRect(&focus, -in, -in);
        outlined(dc, focus, px(radius) - in, primary || onHighlight ? p.accentText : p.accent, std::max(2.f, px(2)));
    }
}
void Parts::paintRing(HDC dc, HWND control, const Part& part, const RECT& r) const {
    float stroke = px(5), size = std::min(r.right, r.bottom) - stroke - px(1), x = (r.right - size) / 2, y = (r.bottom - size) / 2;
    if (size <= 0) return;
    int range = static_cast<int>(SendMessageW(control, PBM_GETRANGE, FALSE, 0)), now = static_cast<int>(SendMessageW(control, PBM_GETPOS, 0, 0));
    {
        Gdiplus::Graphics g(dc); g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias); g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
        Gdiplus::Pen rail(color(palette_.highContrast ? palette_.disabledText : palette_.raised), palette_.highContrast ? px(1) : stroke), bar(color(palette_.accent), stroke);
        bar.SetStartCap(Gdiplus::LineCapRound); bar.SetEndCap(Gdiplus::LineCapRound);
        g.DrawEllipse(&rail, x, y, size, size);
        if (now > 0 && range > 0) { if (now >= range) g.DrawEllipse(&bar, x, y, size, size); else g.DrawArc(&bar, x, y, size, size, -90.f, 360.f * now / range); }
    }
    icon(dc, part.icon, (r.right - px(22)) / 2, (r.bottom - px(22)) / 2, px(22), palette_.highContrast ? palette_.text : palette_.accent);
}
// The arrow at the right end of a card that opens something.
void Parts::arrow(HDC dc, int width, COLORREF c) const {
    Gdiplus::Graphics g(dc); g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    Gdiplus::Pen pen(color(c), px(1.33)); pen.SetStartCap(Gdiplus::LineCapRound); pen.SetEndCap(Gdiplus::LineCapRound); pen.SetLineJoin(Gdiplus::LineJoinRound);
    Gdiplus::PointF points[] = {{px(width - 24), px(18)}, {px(width - 20), px(22)}, {px(width - 24), px(26)}};
    g.DrawLines(&pen, points, 3);
}
HFONT Parts::font(Type type) const {
    auto make = [&](HFONT& f, int size) {
        if (!f) f = CreateFontW(-at(size), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, static_cast<DWORD>(textQuality(glassFonts_)), DEFAULT_PITCH, L"Segoe UI");
        return f;
    };
    switch (type) {
    case Type::Small: return small_; case Type::SmallStrong: return smallStrong_; case Type::Body: return normal_;
    case Type::Strong: return make(strong_, 15); case Type::Large: return make(large_, 18); default: return make(huge_, 28);
    }
}
void Canvas::card(bool chosen, int radius) { card(chosen, radius, blend(p.selected, p.accent, .12 * heat)); }
void Canvas::card(bool chosen, int radius, COLORREF chosenColor) {
    radius_ = radius; RECT all{0, 0, parts_.at(width), parts_.at(height)};
    auto now = parts_.shown(control_, chosen);
    if (p.highContrast) { outlined(dc, all, parts_.px(radius), chosen ? p.accent : p.edge, parts_.px(chosen ? 2 : 1)); return; }
    box(0, 0, width, height, radius, blend(blend(p.field, p.raised, heat), chosenColor, now.sliding ? 0 : now.on));
    if (now.sliding && !noArea(now.mark))
        solid(dc, static_cast<float>(now.mark.left), static_cast<float>(now.mark.top), static_cast<float>(now.mark.right - now.mark.left), static_cast<float>(now.mark.bottom - now.mark.top), parts_.px(radius), chosenColor);
    if (p.glass) glassEdge(dc, all, parts_.px(radius), std::max(1.f, parts_.px(1)));
}
double Canvas::chosen(bool mine) const { return parts_.shown(control_, mine).on; }
void Canvas::box(double x, double y, double w, double h, double r, COLORREF c) const { solid(dc, parts_.px(x), parts_.px(y), parts_.px(w), parts_.px(h), parts_.px(r), c); }
void Canvas::text(const std::wstring& text, double x, double y, double right, Type type, COLORREF c, Side side) const {
    if (side != Side::Left) {
        double room = right - x, size = std::min<double>(room, parts_.textWidth(text, parts_.font(type)) + 1);
        x = side == Side::Right ? right - size : x + (room - size) / 2;
    }
    parts_.write(dc, text, x, y, parts_.at(right), parts_.font(type), c);
}
int Canvas::lines(const std::wstring& text, double x, double y, double right, int lines, double step, Type type, COLORREF c) const {
    HFONT font = parts_.font(type); std::size_t from = 0; int count = 0;
    while (from < text.size() && count < lines) {
        std::size_t to = text.size();
        if (count + 1 < lines && parts_.textWidth(text.substr(from), font) > right - x) {
            HDC target = GetDC(nullptr); auto old = SelectObject(target, font); SIZE size{}; int fits = 0;
            GetTextExtentExPointW(target, text.c_str() + from, static_cast<int>(text.size() - from), parts_.at(right - x), &fits, nullptr, &size);
            SelectObject(target, old); ReleaseDC(nullptr, target);
            to = from + std::max(1, fits);
            auto space = text.rfind(L' ', to); if (space != std::wstring::npos && space > from) to = space; // a word longer than the line is cut
        }
        this->text(text.substr(from, to - from), x, y + count * step, right, type, c); ++count;
        from = to; while (from < text.size() && text[from] == L' ') ++from;
    }
    return count;
}
int Canvas::measure(const std::wstring& text, Type type) const { return parts_.textWidth(text, parts_.font(type)); }
void Canvas::icon(Icon icon, double x, double y, double size, COLORREF c, bool filled) const { ui::icon(dc, icon, parts_.px(x), parts_.px(y), parts_.px(size), c, filled); }
void Canvas::bar(double x, double y, double w, double share, COLORREF c) const {
    box(x, y, w, 6, 3, p.highContrast ? p.disabledText : p.raised); double lit = w * std::max(0., std::min(1., share));
    if (lit > 0) box(x, y, std::max(6., lit), 6, 3, c);
}
void Canvas::ring(double x, double y, double size, double share, COLORREF c) const {
    Gdiplus::Graphics g(dc); g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias); g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    float left = parts_.px(x), top = parts_.px(y), side = parts_.px(size);
    Gdiplus::Pen rail(color(p.highContrast ? p.disabledText : p.raised), parts_.px(p.highContrast ? 1 : 5)), bar(color(c), parts_.px(5));
    bar.SetStartCap(Gdiplus::LineCapRound); bar.SetEndCap(Gdiplus::LineCapRound); g.DrawEllipse(&rail, left, top, side, side);
    if (share >= 1) g.DrawEllipse(&bar, left, top, side, side); else if (share > 0) g.DrawArc(&bar, left, top, side, side, -90.f, static_cast<float>(360 * share));
}
void Canvas::toggle(double x, double y, bool on) const {
    RECT track{parts_.at(x), parts_.at(y), parts_.at(x) + parts_.at(34), parts_.at(y) + parts_.at(20)};
    if (on) box(x, y, 34, 20, 10, accent()); else outlined(dc, track, parts_.px(10), muted(), parts_.px(1.5));
    box(x + (on ? 18 : 4), y + 4, 12, 12, 6, on ? p.canvas : muted());
}
void Canvas::setting(Icon picture, const std::wstring& title, const std::wstring& line, bool active) {
    card(active, compact::rowRadius); icon(picture, 12, 12, 20, active ? accent() : muted());
    text(title, 42, 5, width - 8, Type::Small, this->text()); text(line, 42, 22, width - 8, Type::Small, active ? accent() : muted());
}
void Canvas::curve(const std::vector<double>& shares, double x, double y, double w, double h, COLORREF c) const {
    if (shares.size() < 2) return;
    Gdiplus::Graphics g(dc); g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias); g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    std::vector<Gdiplus::PointF> points;
    for (std::size_t i = 0; i < shares.size(); ++i) points.push_back({parts_.px(x + w * i / (shares.size() - 1)), parts_.px(y + h * (1 - std::max(0., std::min(1., shares[i]))))});
    Gdiplus::Pen pen(color(c), parts_.px(1.5)); pen.SetLineJoin(Gdiplus::LineJoinRound); pen.SetStartCap(Gdiplus::LineCapRound); pen.SetEndCap(Gdiplus::LineCapRound);
    g.DrawLines(&pen, points.data(), static_cast<INT>(points.size()));
}
// The knob keeps half its size free at both ends, so it never leaves the line.
void Parts::paintSlider(HDC dc, HWND control, const RECT& r) const {
    const auto& p = palette_; fill(dc, r, p.highContrast ? p.canvas : p.field);
    int most = std::max<int>(1, static_cast<int>(SendMessageW(control, TBM_GETRANGEMAX, 0, 0))), now = static_cast<int>(SendMessageW(control, TBM_GETPOS, 0, 0));
    bool enabled = IsWindowEnabled(control) != FALSE; float width = static_cast<float>(r.right), middle = r.bottom / 2.f, knob = px(16), x = (width - knob) * now / most;
    solid(dc, 0, middle - px(3), width, px(6), px(3), p.highContrast ? p.disabledText : p.raised);
    solid(dc, 0, middle - px(3), x + knob / 2, px(6), px(3), enabled ? p.accent : p.disabledText);
    if (GetFocus() == control && showsFocus(control)) solid(dc, x - px(2), middle - knob / 2 - px(2), knob + px(4), knob + px(4), knob, p.accent);
    solid(dc, x, middle - knob / 2, knob, knob, knob / 2, enabled ? p.text : p.disabledText);
}
bool Parts::slide(HWND control, Part& part, UINT message, LPARAM l) {
    if (message == WM_CAPTURECHANGED) { part.grip = -1; return true; }
    bool down = message == WM_LBUTTONDOWN || message == WM_LBUTTONDBLCLK;
    if (!down && message != WM_LBUTTONUP && (message != WM_MOUSEMOVE || part.grip < 0)) return false;
    if (down) { SetFocus(control); part.grip = 0; SetCapture(control); }
    RECT r{}; GetClientRect(control, &r); int most = static_cast<int>(SendMessageW(control, TBM_GETRANGEMAX, 0, 0)); double knob = px(16);
    int next = static_cast<int>(std::lround(std::max(0., std::min(1., (GET_X_LPARAM(l) - knob / 2) / std::max(1., r.right - knob))) * most));
    if (message != WM_LBUTTONUP || part.grip >= 0) {
        SendMessageW(control, TBM_SETPOS, TRUE, next);
        SendMessageW(GetParent(control), WM_HSCROLL, MAKEWPARAM(message == WM_LBUTTONUP ? TB_THUMBPOSITION : TB_THUMBTRACK, next), reinterpret_cast<LPARAM>(control));
    }
    if (message == WM_LBUTTONUP) { part.grip = -1; if (GetCapture() == control) ReleaseCapture(); }
    return true;
}
void Parts::paintTrack(HDC dc, HWND control, const RECT& r) const {
    SCROLLINFO info{}; info.cbSize = sizeof(info); info.fMask = SIF_ALL; GetScrollInfo(control, SB_CTL, &info);
    // The control may be wider than the line, so it is easier to grab.
    float width = px(compact::trackWidth), x = (r.right - width) / 2;
    auto thumb = compact::thumb(r.bottom, info.nMax + 1, static_cast<int>(info.nPage), info.nPos);
    solid(dc, x, 0, width, static_cast<float>(r.bottom), width / 2, palette_.highContrast ? palette_.disabledText : palette_.field);
    solid(dc, x, static_cast<float>(thumb.x), width, static_cast<float>(thumb.width), width / 2,
        palette_.highContrast ? palette_.text : blend(palette_.divider, palette_.muted, hover_.value(control)));
}
bool Parts::draw(const DRAWITEMSTRUCT& item) {
    auto found = parts_.find(item.hwndItem);
    if (found == parts_.end()) return false;
    if (item.CtlType == ODT_COMBOBOX && (item.itemState & ODS_COMBOBOXEDIT || item.itemID == static_cast<UINT>(-1))) return true; // the card, painted elsewhere
    Buffered canvas(item.hDC, item.rcItem);
    if (item.CtlType == ODT_COMBOBOX) { // a line of the open list
        bool lit = (item.itemState & ODS_SELECTED) != 0; std::wstring text(static_cast<std::size_t>(std::max<LRESULT>(0, SendMessageW(item.hwndItem, CB_GETLBTEXTLEN, item.itemID, 0))) + 1, L'\0');
        SendMessageW(item.hwndItem, CB_GETLBTEXT, item.itemID, reinterpret_cast<LPARAM>(&text[0])); text.pop_back();
        fill(canvas.dc(), item.rcItem, lit ? palette_.selected : palette_.field);
        RECT line = item.rcItem; line.left += at(12); label(canvas.dc(), text, line, small_, lit && palette_.highContrast ? palette_.accentText : lit ? palette_.accent : palette_.text);
        return true;
    }
    paint(canvas.dc(), item.hwndItem, found->second, item.itemState | (showsFocus(item.hwndItem) ? 0 : ODS_NOFOCUSRECT));
    return true;
}
void Parts::paintNative(HWND control, const Part& part, HDC dc, const RECT& whole) const {
    const auto& p = palette_; bool focused = GetFocus() == control, enabled = IsWindowEnabled(control) != FALSE;
    fill(dc, whole, p.canvas);
    if (typed(part.kind)) {
        solid(dc, 0, 0, static_cast<float>(whole.right), static_cast<float>(whole.bottom), px(compact::cardRadius), p.field);
        COLORREF edge = part.danger ? p.danger : focused ? p.accent : part.kind == Kind::Number && !p.highContrast ? p.field : p.edge;
        outlined(dc, whole, px(compact::cardRadius), edge, focused || part.danger ? px(1.5) : px(1));
        if (part.kind == Kind::Number) {
            RECT name{at(4), at(10), whole.right - at(4), at(27)}, unit{at(4), at(68), whole.right - at(4), at(85)};
            label(dc, part.title, name, small_, p.muted, DT_CENTER); label(dc, part.state, unit, small_, p.muted, DT_CENTER);
        }
        return;
    }
    COLORREF muted = enabled ? p.muted : p.disabledText;
    solid(dc, 0, 0, static_cast<float>(whole.right), static_cast<float>(whole.bottom), px(compact::rowRadius), enabled ? blend(p.field, p.raised, hover_.value(control)) : p.field);
    if (p.highContrast) outlined(dc, whole, px(compact::rowRadius), p.edge, px(1));
    int left = part.arrow ? 42 : 38, right = whole.right - at(part.arrow ? 34 : 6);
    icon(dc, part.icon, px(part.arrow ? 12 : 10), px(12), px(20), enabled ? (p.highContrast ? p.text : p.accent) : p.disabledText);
    write(dc, part.title, left, 5, right, small_, enabled && part.arrow ? p.text : muted);
    if (!enabled) write(dc, part.state, left, 22, right, small_, p.disabledText);
    if (focused) outlined(dc, whole, px(compact::rowRadius), p.accent, std::max(2.f, px(2)));
}
// What the native control shows inside its card. False leaves the drawing to Windows.
bool Parts::paintInside(HWND control, const Part& part, WPARAM w, UINT message) {
    RECT r{}; GetClientRect(control, &r);
    if (part.kind == Kind::Number || (part.kind == Kind::Field && (GetWindowTextLengthW(control) || part.state.empty()))) return false;
    PAINTSTRUCT info{}; HDC target = message == WM_PAINT ? BeginPaint(control, &info) : reinterpret_cast<HDC>(w);
    if (part.kind == Kind::Choice) {
        Buffered canvas(target, r);
        paint(canvas.dc(), control, part, (IsWindowEnabled(control) ? 0 : ODS_DISABLED) | (GetFocus() == control ? ODS_FOCUS : 0) | (showsFocus(control) ? 0 : ODS_NOFOCUSRECT));
    } else if (part.kind == Kind::Field) {
        Buffered canvas(target, r); fill(canvas.dc(), r, palette_.field);
        RECT line = r, text{}; SendMessageW(control, EM_GETRECT, 0, reinterpret_cast<LPARAM>(&text)); line.left = text.left; // where typing starts
        label(canvas.dc(), part.state, line, normal_, palette_.muted);
    } else if (IsWindowEnabled(control)) {
        // Windows cannot color a time. Draw it normally, then map its light pixels onto our colors.
        BITMAPINFO bits{}; bits.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bits.bmiHeader.biWidth = r.right; bits.bmiHeader.biHeight = -r.bottom;
        bits.bmiHeader.biPlanes = 1; bits.bmiHeader.biBitCount = 32; void* memory = nullptr;
        HDC dc = CreateCompatibleDC(target); HBITMAP bitmap = r.right > 0 && r.bottom > 0 ? CreateDIBSection(target, &bits, DIB_RGB_COLORS, &memory, nullptr, 0) : nullptr;
        if (bitmap) {
            auto old = SelectObject(dc, bitmap); fill(dc, r, RGB(255,255,255));
            DefSubclassProc(control, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT | PRF_ERASEBKGND);
            for (int i = 0; i < 2; ++i) { RECT edge{i, i, r.right - i, r.bottom - i}; FrameRect(dc, &edge, GetStockBrush(WHITE_BRUSH)); } // its own border
            GdiFlush();
            COLORREF back = palette_.highContrast ? palette_.field : blend(palette_.field, palette_.raised, hover_.value(control)); auto pixel = static_cast<BYTE*>(memory);
            for (int i = 0; i < r.right * r.bottom; ++i, pixel += 4) {
                COLORREF c = blend(part.arrow ? palette_.muted : palette_.text, back, (pixel[2] * 77 + pixel[1] * 151 + pixel[0] * 28) / 65280.);
                pixel[0] = GetBValue(c); pixel[1] = GetGValue(c); pixel[2] = GetRValue(c);
            }
            BitBlt(target, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY); SelectObject(dc, old); DeleteObject(bitmap);
        }
        DeleteDC(dc);
    }
    if (message == WM_PAINT) EndPaint(control, &info);
    return true;
}
// Windows runs its own loop while a scroll bar is held, and draws in it. This one leaves the drawing to us.
bool Parts::trackMouse(HWND control, Part& part, UINT message, LPARAM l) {
    if (message != WM_LBUTTONDOWN && message != WM_LBUTTONDBLCLK && message != WM_MOUSEMOVE && message != WM_LBUTTONUP && message != WM_CAPTURECHANGED) return false;
    if (message == WM_CAPTURECHANGED) { part.grip = -1; return true; }
    if (message == WM_LBUTTONUP) { if (GetCapture() == control) ReleaseCapture(); part.grip = -1; return true; }
    SCROLLINFO info{}; info.cbSize = sizeof(info); info.fMask = SIF_ALL; GetScrollInfo(control, SB_CTL, &info);
    RECT r{}; GetClientRect(control, &r); int y = GET_Y_LPARAM(l), page = static_cast<int>(info.nPage), last = info.nMax + 1 - page;
    auto thumb = compact::thumb(r.bottom, info.nMax + 1, page, info.nPos);
    auto ask = [&](int code, int position = 0) { SendMessageW(GetParent(control), WM_VSCROLL, MAKEWPARAM(code, position), reinterpret_cast<LPARAM>(control)); };
    if (message == WM_MOUSEMOVE) {
        if (part.grip < 0) return false;
        int room = r.bottom - thumb.width;
        if (room > 0 && last > 0) ask(SB_THUMBTRACK, std::max(0, std::min(last, static_cast<int>(std::lround(static_cast<double>(y - part.grip) * last / room)))));
        return true;
    }
    if (y < thumb.x) ask(SB_PAGEUP); else if (y >= thumb.right()) ask(SB_PAGEDOWN);
    else { part.grip = y - thumb.x; SetCapture(control); }
    return true;
}
LRESULT CALLBACK Parts::procedure(HWND control, UINT message, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data) {
    auto self = reinterpret_cast<Parts*>(data);
    auto found = self->parts_.find(control);
    if (found == self->parts_.end()) return DefSubclassProc(control, message, w, l);
    auto& part = found->second;
    if (native(part.kind)) {
        switch (message) {
        case WM_DESTROY: announce(control, nullptr); break;
        case WM_NCDESTROY:
            self->hover_.set(control, false); self->parts_.erase(found); RemovePropW(control, L"Perch.Part");
            RemoveWindowSubclass(control, procedure, subclassId); return DefSubclassProc(control, message, w, l);
        case WM_ERASEBKGND: return 1;
        case WM_MOUSEMOVE: case WM_NCMOUSEMOVE: {
            TRACKMOUSEEVENT leave{sizeof(leave), static_cast<DWORD>(TME_LEAVE | (message == WM_NCMOUSEMOVE ? TME_NONCLIENT : 0)), control, 0}; TrackMouseEvent(&leave);
            self->hover_.set(control, true); break;
        }
        case WM_MOUSELEAVE: case WM_NCMOUSELEAVE: if (!pointerStillOver(control)) self->hover_.set(control, false); break;
        case WM_PAINT: case WM_PRINTCLIENT: if (self->paintInside(control, part, w, message)) return 0; break;
        // The card around a text field or a time is that window's own frame.
        case WM_NCCALCSIZE: if (part.kind != Kind::Choice) {
            auto& r = w ? reinterpret_cast<NCCALCSIZE_PARAMS*>(l)->rgrc[0] : *reinterpret_cast<RECT*>(l);
            int height = r.bottom - r.top, line = self->at(21);
            if (part.kind == Kind::Number) { int side = self->at(8); r.left += side; r.right = std::max(r.left, r.right - side); r.bottom = std::min(r.bottom, r.top + self->at(66)); r.top = std::min(r.bottom, r.top + self->at(28)); return 0; }
            int top = part.kind == Kind::Field ? std::max(0, (height - line) / 2) : self->at(21);
            r.left += self->at(part.kind == Kind::Field ? 14 : part.arrow ? 38 : 34); // a time keeps a small margin of its own
            r.right = std::max(r.left, r.right - static_cast<LONG>(self->at(part.kind == Kind::Field ? 14 : 4) + self->at(part.reserve)));
            r.bottom = std::min(r.bottom, r.top + top + line); r.top = std::min(r.bottom, r.top + top); return 0;
        } break;
        case WM_NCPAINT: if (part.kind != Kind::Choice) {
            RECT whole{}, inner{}; GetWindowRect(control, &whole); GetClientRect(control, &inner); MapWindowPoints(control, nullptr, reinterpret_cast<POINT*>(&inner), 2);
            OffsetRect(&inner, -whole.left, -whole.top); OffsetRect(&whole, -whole.left, -whole.top);
            HDC dc = GetWindowDC(control);
            if (IsWindowEnabled(control) || typed(part.kind)) ExcludeClipRect(dc, inner.left, inner.top, inner.right, inner.bottom);
            { Buffered canvas(dc, whole); self->paintNative(control, part, canvas.dc(), whole); }
            ReleaseDC(control, dc); return 0;
        } break;
        case WM_NCHITTEST: if (part.kind != Kind::Choice) { auto hit = DefSubclassProc(control, message, w, l); return hit == HTCLIENT ? hit : HTBORDER; } break;
        case WM_NCLBUTTONDOWN: if (part.kind != Kind::Choice) {
            if (IsWindowEnabled(control)) { SetFocus(control); if (typed(part.kind)) SendMessageW(control, EM_SETSEL, GetWindowTextLengthW(control), GetWindowTextLengthW(control)); }
            return 0;
        } break;
        case WM_SETCURSOR: if (typed(part.kind) && LOWORD(l) == HTBORDER) { SetCursor(LoadCursor(nullptr, IDC_IBEAM)); return TRUE; } break;
        case WM_SIZE: if (part.kind == Kind::Field && part.reserve) {
            // A hole for the button, so clicks and drawing reach it.
            RECT r{}; GetWindowRect(control, &r); int width = r.right - r.left, height = r.bottom - r.top, margin = self->at(6); // clear of the round outline
            HRGN all = CreateRectRgn(0, 0, width, height), hole = CreateRectRgn(width - self->at(part.reserve - 2) + 1, margin, width - margin, height - margin);
            CombineRgn(all, all, hole, RGN_DIFF); DeleteObject(hole); SetWindowRgn(control, all, FALSE);
        } break;
        }
        LRESULT answer = DefSubclassProc(control, message, w, l);
        switch (message) {
        case WM_SETFOCUS: case WM_KILLFOCUS: case WM_ENABLE: case CB_SETCURSEL: case WM_UPDATEUISTATE: case WM_COMMAND: self->show(control); break;
        case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_KEYDOWN: if (part.kind == Kind::Choice) self->show(control); break;
        case WM_SIZE: if (part.kind == Kind::Field) SendMessageW(control, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0); break; // needs the real width
        case WM_KEYUP: case WM_CHAR: case WM_SETTEXT: if (part.kind == Kind::Field && !GetWindowTextLengthW(control)) self->show(control);
        }
        return answer;
    }
    bool selfDrawn = (GetWindowLongPtrW(control, GWL_STYLE) & BS_TYPEMASK) == BS_OWNERDRAW && part.kind != Kind::Ring && part.kind != Kind::Track && part.kind != Kind::Slider && part.kind != Kind::Picture;
    bool track = part.kind == Kind::Track, slider = part.kind == Kind::Slider;
    if (message == WM_DESTROY && (part.kind == Kind::Ring || track || slider)) announce(control, nullptr);
    if (message == WM_NCDESTROY) {
        self->hover_.set(control, false); self->forget(control);
        self->parts_.erase(found); self->painters_.erase(control); RemovePropW(control, L"Perch.Part");
        RemoveWindowSubclass(control, procedure, subclassId); return DefSubclassProc(control, message, w, l);
    }
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_MOUSEMOVE && part.kind != Kind::Ring) {
        TRACKMOUSEEVENT leave{sizeof(leave), TME_LEAVE, control, 0}; TrackMouseEvent(&leave); self->hover_.set(control, true);
    } else if (message == WM_MOUSELEAVE && !pointerStillOver(control)) self->hover_.set(control, false);
    if (track && self->trackMouse(control, part, message, l)) return 0;
    if (slider && self->slide(control, part, message, l)) return 0;
    if (!selfDrawn && (message == WM_PAINT || message == WM_PRINTCLIENT)) {
        UINT state = 0;
        if (part.kind != Kind::Ring && part.kind != Kind::Picture && !track && !slider) {
            auto now = SendMessageW(control, BM_GETSTATE, 0, 0);
            state = (now & BST_CHECKED ? ODS_CHECKED : 0) | (now & BST_PUSHED ? ODS_SELECTED : 0) | (IsWindowEnabled(control) ? 0 : ODS_DISABLED)
                | (GetFocus() == control ? ODS_FOCUS : 0) | (showsFocus(control) ? 0 : ODS_NOFOCUSRECT);
        }
        RECT r{}; GetClientRect(control, &r); PAINTSTRUCT info{};
        HDC dc = message == WM_PAINT ? BeginPaint(control, &info) : reinterpret_cast<HDC>(w);
        { Buffered canvas(dc, r); self->paint(canvas.dc(), control, part, state); }
        if (message == WM_PAINT) EndPaint(control, &info);
        return 0;
    }
    // Two quick clicks are two clicks. Windows would report the second one as a double click.
    if (selfDrawn && message == WM_LBUTTONDBLCLK) message = WM_LBUTTONDOWN;
    LRESULT result = DefSubclassProc(control, message, w, l);
    // Windows draws the control directly in these cases, so ours follows at once.
    if (!selfDrawn) switch (message) {
    case BM_SETCHECK: case BM_SETSTATE: case BM_SETSTYLE: case WM_ENABLE: case WM_SETTEXT: case WM_SETFOCUS: case WM_KILLFOCUS: case WM_UPDATEUISTATE:
    case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK: case WM_KEYDOWN: case WM_KEYUP: case WM_CAPTURECHANGED: case TBM_SETPOS: case WM_MOUSEWHEEL:
        if (IsWindowVisible(control)) self->show(control, true);
    }
    return result;
}
} }
