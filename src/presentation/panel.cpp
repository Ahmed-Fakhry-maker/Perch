#include "panel.h"

#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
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
    if (canvas_) DeleteObject(canvas_);
    if (field_) DeleteObject(field_);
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
void Panel::setText(HWND child, const std::wstring& text) {
    if (!child || windowText(child) == text) return;
    SetWindowTextW(child, text.c_str()); InvalidateRect(child, nullptr, FALSE);
}
void Panel::place(HWND child, int x, int y, int width, int height) {
    if (!child) return;
    if (isClass(child, L"COMBOBOX")) height = std::max(height, 260); // the height of the open list
    RECT next{px(x), px(y), 0, 0}, now{};
    // Both edges are rounded the same way, so neighbors keep their gap and nothing passes the end.
    next.right = std::max(1, px(x + width) - static_cast<int>(next.left)); next.bottom = std::max(1, px(y + height) - static_cast<int>(next.top));
    GetWindowRect(child, &now); MapWindowPoints(nullptr, window_, reinterpret_cast<POINT*>(&now), 2);
    if (now.left != next.left || now.top != next.top || now.right - now.left != next.right || now.bottom - now.top != next.bottom)
        MoveWindow(child, next.left, next.top, next.right, next.bottom, TRUE);
}
void Panel::relayout() { if (window_) layout(); }
void Panel::makeBrushes() {
    palette_ = Palette{}; palette_.update();
    if (canvas_) DeleteObject(canvas_);
    if (field_) DeleteObject(field_);
    canvas_ = CreateSolidBrush(palette_.canvas); field_ = CreateSolidBrush(palette_.field);
    if (window_) { parts.attach(window_, palette_, dpi_); RedrawWindow(window_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN); }
}
void Panel::layout() {
    if (arranging_) return;
    RECT client{}; GetClientRect(window_, &client);
    arranging_ = true;
    try { arrange(MulDiv(client.right, 96, dpi_)); } catch (...) { arranging_ = false; throw; }
    arranging_ = false;
    // Parts keep their old pixels on a shrink unless invalidated.
    RedrawWindow(window_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}
LRESULT Panel::dispatch(UINT message, WPARAM w, LPARAM l) {
    bool handled = false;
    LRESULT answer = this->message(message, w, l, handled);
    if (handled) return answer;
    switch (message) {
    case WM_CREATE: dpi_ = windowDpi(window_); makeBrushes(); build(); built_ = true; layout(); return 0;
    case WM_SIZE: if (w != SIZE_MINIMIZED && built_) layout(); return 0;
    case WM_DPICHANGED: {
        dpi_ = HIWORD(w); parts.attach(window_, palette_, dpi_); auto r = reinterpret_cast<RECT*>(l);
        SetWindowPos(window_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        layout(); return 0;
    }
    case WM_SETTINGCHANGE: case WM_THEMECHANGED: makeBrushes(); return 0;
    case WM_COMMAND: if (l) command(LOWORD(w), HIWORD(w)); return 0;
    case WM_TIMER: timer(w); return 0;
    case toolHeaderMessage: return header(*reinterpret_cast<ToolHeader*>(l));
    case toolPickMessage: picked(static_cast<int>(w)); return 0;
    case WM_VSCROLL: if (l) scrolled(reinterpret_cast<HWND>(l), Parts::scrolled(reinterpret_cast<HWND>(l), w)); return 0;
    case WM_DRAWITEM: return parts.draw(*reinterpret_cast<DRAWITEMSTRUCT*>(l));
    case WM_CTLCOLORSTATIC: { // only a field that cannot be typed in now asks for this
        auto dc = reinterpret_cast<HDC>(w); bool edit = isClass(reinterpret_cast<HWND>(l), L"EDIT");
        SetTextColor(dc, IsWindowEnabled(reinterpret_cast<HWND>(l)) ? palette_.text : palette_.disabledText); SetBkColor(dc, edit ? palette_.field : palette_.canvas);
        return reinterpret_cast<LRESULT>(edit ? field_ : canvas_);
    }
    case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: {
        auto dc = reinterpret_cast<HDC>(w); SetTextColor(dc, palette_.text); SetBkColor(dc, palette_.field);
        return reinterpret_cast<LRESULT>(field_);
    }
    case WM_ERASEBKGND: { RECT r{}; GetClientRect(window_, &r); FillRect(reinterpret_cast<HDC>(w), &r, canvas_); return 1; }
    case WM_CLOSE: closeTool(window_); return 0;
    case WM_NCDESTROY: SetWindowLongPtrW(window_, GWLP_USERDATA, 0); window_ = nullptr; built_ = false; return 0;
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
