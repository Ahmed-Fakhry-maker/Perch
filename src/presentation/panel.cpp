#include "panel.h"
#include "tool_panel.h"

#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif
#ifndef EM_SETCUEBANNER
#define EM_SETCUEBANNER 0x1501
#endif

namespace dayapp { namespace ui {
namespace {
bool isClass(HWND control, const wchar_t* expected) {
    wchar_t name[40]{}; GetClassNameW(control, name, 40); return !_wcsicmp(name, expected);
}
bool isCheckbox(HWND control) {
    auto type = GetWindowLongPtrW(control, GWL_STYLE) & BS_TYPEMASK;
    return isClass(control, L"BUTTON") && (type == BS_AUTOCHECKBOX || type == BS_CHECKBOX || type == BS_AUTORADIOBUTTON);
}
}

Panel::Panel(const wchar_t* className, const wchar_t* title) : className_(className), title_(title) {}
Panel::~Panel() {
    if (IsWindow(window_)) DestroyWindow(window_);
    for (HFONT f : fonts_) if (f) DeleteObject(f);
    if (canvas_) DeleteObject(canvas_);
    if (surface_) DeleteObject(surface_);
}
HWND Panel::show(HWND parent) {
    if (!IsWindow(window_)) createTool(parent, className_.c_str(), title_.c_str(), procedure, this);
    opened();
    return first();
}
bool Panel::translate(MSG& message) {
    if (!belongsTo(window_, message) || message.message != WM_KEYDOWN) return false;
    HWND focus = GetFocus();
    if (droppedDown(focus)) return false;
    if (key(message)) return true;
    if (message.wParam == VK_ESCAPE) { closeTool(window_); return true; }
    if (message.wParam == VK_RETURN && focus && isClass(focus, L"BUTTON") && !isCheckbox(focus)) {
        if (IsWindowEnabled(focus)) SendMessageW(focus, BM_CLICK, 0, 0);
        return true;
    }
    return false;
}
HWND Panel::control(const wchar_t* kind, const std::wstring& text, int id, DWORD style, DWORD exStyle) {
    HWND child = CreateWindowExW(exStyle, kind, text.c_str(), WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, window_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
    if (!child) throw std::runtime_error("Could not create a control in this tool.");
    setFont(child, Font::Normal);
    return child;
}
HWND Panel::label(const std::wstring& text, Font kind, DWORD style) {
    HWND result = control(L"STATIC", text, 0, SS_NOPREFIX | style);
    setFont(result, kind);
    return result;
}
HWND Panel::button(const std::wstring& text, int id) { return control(L"BUTTON", text, id, WS_TABSTOP | BS_OWNERDRAW); }
HWND Panel::check(const std::wstring& text, int id, bool on) {
    HWND box = control(L"BUTTON", text, id, WS_TABSTOP | BS_AUTOCHECKBOX | BS_MULTILINE);
    SetWindowTheme(box, L"", L""); // a themed checkbox ignores the text color, so dark mode would hide it
    setChecked(box, on);
    return box;
}
HWND Panel::choice(int id, const std::vector<std::wstring>& items, int chosen) {
    HWND combo = control(L"COMBOBOX", L"", id, WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST);
    for (const auto& item : items) SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item.c_str()));
    if (chosen >= 0) SendMessageW(combo, CB_SETCURSEL, chosen, 0);
    return combo;
}
HWND Panel::field(int id, const std::wstring& hint, int limit, DWORD style) {
    HWND edit = control(L"EDIT", L"", id, WS_TABSTOP | style, WS_EX_CLIENTEDGE);
    SendMessageW(edit, EM_LIMITTEXT, limit, 0);
    if (!hint.empty()) SendMessageW(edit, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(hint.c_str()));
    return edit;
}
HWND Panel::art(int id, const std::wstring& name) { return control(L"STATIC", name, id, SS_OWNERDRAW | SS_NOTIFY); }
void Panel::setFont(HWND child, Font kind) {
    for (auto& entry : fontOf_) if (entry.first == child) { entry.second = kind; SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(font(kind)), TRUE); return; }
    fontOf_.push_back({child, kind});
    SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(font(kind)), TRUE);
}
void Panel::setText(HWND child, const std::wstring& text) {
    if (!child || windowText(child) == text) return;
    SetWindowTextW(child, text.c_str()); InvalidateRect(child, nullptr, FALSE);
}
void Panel::place(HWND child, int x, int y, int width, int height) {
    if (!child) return;
    if (isClass(child, L"COMBOBOX")) height = std::max(height, 260); // the height of the open list
    placements_.push_back({child, x, y, width, height});
}
void Panel::relayout() { if (window_) layout(); }
void Panel::say(const std::wstring& text, bool error) {
    if (compact()) { sayInNotch(window_, text, error); return; }
    if (!status_) return;
    statusError_ = error; setText(status_, text); InvalidateRect(status_, nullptr, TRUE);
}
void Panel::makeFonts() {
    for (HFONT& f : fonts_) { if (f) DeleteObject(f); f = nullptr; }
    auto make = [&](int size, int weight) { return CreateFontW(-px(size), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI"); };
    fonts_[0] = make(15, FW_NORMAL); fonts_[1] = make(13, FW_NORMAL); fonts_[2] = make(15, FW_SEMIBOLD);
    fonts_[3] = make(22, FW_SEMIBOLD); fonts_[4] = make(44, FW_SEMIBOLD);
    for (auto& entry : fontOf_) if (IsWindow(entry.first)) SendMessageW(entry.first, WM_SETFONT, reinterpret_cast<WPARAM>(font(entry.second)), TRUE);
}
void Panel::makeBrushes() {
    palette = Palette{}; palette.update();
    if (canvas_) DeleteObject(canvas_);
    if (surface_) DeleteObject(surface_);
    canvas_ = CreateSolidBrush(palette.canvas); surface_ = CreateSolidBrush(compact() ? palette.field : palette.surface);
    if (window_) { parts.attach(window_, palette, dpi_); RedrawWindow(window_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN); }
}
void Panel::layout() {
    if (arranging_) return;
    RECT client{}; GetClientRect(window_, &client);
    int width = MulDiv(client.right, 96, dpi_), content = std::max(200, std::min(width - 48, 620)), margin = std::max(12, (width - content) / 2);
    if (compact()) { content = width; margin = 0; }
    arranging_ = true; placements_.clear();
    int needed = 0;
    try { needed = arrange(content) + (compact() ? 0 : 16); } catch (...) { arranging_ = false; throw; }
    arranging_ = false;
    viewport_.begin(window_, dpi_, needed);
    for (const auto& p : placements_) viewport_.place(p.control, margin + p.x, p.y, p.width, p.height);
    // Owner-drawn controls keep their old pixels on a shrink unless invalidated.
    RedrawWindow(window_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}
void Panel::chevron(HDC dc, const RECT& r, bool right, COLORREF c) const {
    Gdiplus::Graphics g(dc); g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    float size = static_cast<float>(px(16)), x = (r.left + r.right) / 2.f - size / 2, y = (r.top + r.bottom) / 2.f - size / 2;
    Gdiplus::Pen pen(color(c), std::max(1.4f, size / 10)); pen.SetStartCap(Gdiplus::LineCapRound); pen.SetEndCap(Gdiplus::LineCapRound);
    float tip = right ? .64f : .36f, back = right ? .38f : .62f;
    g.DrawLine(&pen, x + size * back, y + size * .2f, x + size * tip, y + size * .5f);
    g.DrawLine(&pen, x + size * tip, y + size * .5f, x + size * back, y + size * .8f);
}
void Panel::drawButton(const DRAWITEMSTRUCT& item, bool accent, bool on, const wchar_t* shown) {
    bool disabled = (item.itemState & ODS_DISABLED) != 0, pressed = (item.itemState & ODS_SELECTED) != 0;
    COLORREF back = disabled ? palette.disabledSurface : accent ? (pressed ? palette.accentPressed : palette.accent) : on || pressed ? palette.selected : palette.surface;
    COLORREF fore = disabled ? palette.muted : accent || (on && palette.highContrast) ? palette.accentText : palette.text;
    fill(item.hDC, item.rcItem, palette.canvas);
    rounded(item.hDC, item.rcItem, static_cast<float>(px(9)), back, accent ? back : on ? palette.accent : palette.line);
    RECT r = item.rcItem;
    std::wstring text = shown ? std::wstring(shown) : windowText(item.hwndItem);
    if (on && !accent) {
        SIZE size{};
        HDC dc = item.hDC; auto old = SelectObject(dc, font(Font::Normal));
        GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size); SelectObject(dc, old);
        int total = size.cx + px(20), x = std::max<int>(r.left + px(4), (r.left + r.right - total) / 2);
        icon(dc, Icon::Check, static_cast<float>(x), static_cast<float>((r.top + r.bottom - px(14)) / 2), static_cast<float>(px(14)), palette.highContrast ? fore : palette.accent);
        r.left = x + px(20);
        ui::label(dc, text, r, font(Font::Normal), fore);
    } else if (!text.empty()) ui::label(item.hDC, text, r, font(Font::Normal), fore, DT_CENTER);
    if ((item.itemState & ODS_FOCUS) && !(SendMessageW(item.hwndItem, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS)) {
        RECT focus = item.rcItem; InflateRect(&focus, -px(3), -px(3));
        outlined(item.hDC, focus, static_cast<float>(px(7)), accent ? palette.accentText : palette.accent, static_cast<float>(std::max(2, px(2))));
    }
}
LRESULT Panel::dispatch(UINT message, WPARAM w, LPARAM l) {
    bool handled = false;
    LRESULT answer = this->message(message, w, l, handled);
    if (handled) return answer;
    switch (message) {
    case WM_CREATE:
        dpi_ = windowDpi(window_); makeFonts(); makeBrushes(); build(); built_ = true;
        viewport_.attach(window_, [this] { layout(); }); layout(); return 0;
    case WM_SIZE: if (w != SIZE_MINIMIZED && built_) layout(); return 0;
    case WM_DPICHANGED: {
        dpi_ = HIWORD(w); makeFonts(); parts.attach(window_, palette, dpi_); auto r = reinterpret_cast<RECT*>(l);
        SetWindowPos(window_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        layout(); return 0;
    }
    case WM_SETTINGCHANGE: case WM_THEMECHANGED: makeBrushes(); return 0;
    case WM_COMMAND: if (l) command(LOWORD(w), HIWORD(w)); return 0;
    case WM_TIMER: timer(w); return 0;
    case toolHeaderMessage: return header(*reinterpret_cast<ToolHeader*>(l));
    case toolPickMessage: picked(static_cast<int>(w)); return 0;
    case WM_VSCROLL: if (l) scrolled(reinterpret_cast<HWND>(l), Parts::scrolled(reinterpret_cast<HWND>(l), w)); return 0;
    case WM_DRAWITEM: {
        auto& item = *reinterpret_cast<DRAWITEMSTRUCT*>(l);
        if (!parts.draw(item) && !draw(item)) drawButton(item, primary(static_cast<int>(item.CtlID)));
        return TRUE;
    }
    case WM_CTLCOLORSTATIC: {
        auto dc = reinterpret_cast<HDC>(w); auto child = reinterpret_cast<HWND>(l);
        COLORREF text = palette.muted;
        if (compact() && isClass(child, L"EDIT")) { // a field that cannot be typed in now
            SetTextColor(dc, IsWindowEnabled(child) ? palette.text : palette.disabledText); SetBkColor(dc, palette.field);
            return reinterpret_cast<LRESULT>(surface_);
        }
        if (child == status_) text = statusError_ ? palette.danger : palette.text;
        else if (isCheckbox(child)) text = IsWindowEnabled(child) ? palette.text : palette.muted;
        else for (auto& entry : fontOf_) if (entry.first == child && entry.second != Font::Normal && entry.second != Font::Small) text = palette.text;
        SetTextColor(dc, text); SetBkColor(dc, palette.canvas); return reinterpret_cast<LRESULT>(canvas_);
    }
    case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: {
        auto dc = reinterpret_cast<HDC>(w); SetTextColor(dc, palette.text); SetBkColor(dc, compact() ? palette.field : palette.surface);
        return reinterpret_cast<LRESULT>(surface_);
    }
    case WM_ERASEBKGND: { RECT r{}; GetClientRect(window_, &r); FillRect(reinterpret_cast<HDC>(w), &r, canvas_); return 1; }
    case WM_CLOSE: closeTool(window_); return 0;
    case WM_NCDESTROY: SetWindowLongPtrW(window_, GWLP_USERDATA, 0); window_ = nullptr; fontOf_.clear(); status_ = nullptr; built_ = false; return 0;
    }
    return DefWindowProcW(window_, message, w, l);
}
LRESULT CALLBACK Panel::procedure(HWND hwnd, UINT message, WPARAM w, LPARAM l) {
    auto self = reinterpret_cast<Panel*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        self = static_cast<Panel*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
        self->window_ = hwnd; SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (!self) return DefWindowProcW(hwnd, message, w, l);
    try { return self->dispatch(message, w, l); }
    catch (const std::exception& error) {
        if (message == WM_CREATE) return -1;
        try { self->say(fromUtf8(error.what()), true); } catch (...) {}
        return 0;
    }
}
} }
