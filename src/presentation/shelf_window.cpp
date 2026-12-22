#include "shelf_window.h"
#include "../domain/file_shelf.h"
#include "theme.h"
#include "tool_panel.h"
#include "../platform/share.h"
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <cstdio>

#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif
#ifndef LVS_EX_DOUBLEBUFFER
#define LVS_EX_DOUBLEBUFFER 0x00010000
#endif

namespace dayapp {
namespace {
enum { Files = 1001, Open, Reveal, Remove, Clear, AddFiles, Share };
// Network folders that are only unreachable for now stay on the shelf.
bool missing(const std::wstring& path) {
    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) return false;
    auto error = GetLastError();
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
}
struct ItemList {
    std::vector<PIDLIST_ABSOLUTE> items;
    ~ItemList() { for (auto item : items) CoTaskMemFree(item); }
};
}

struct ShelfWindow::Impl {
    HWND window = nullptr, intro = nullptr, list = nullptr, status = nullptr, hint = nullptr;
    HWND openButton = nullptr, revealButton = nullptr, removeButton = nullptr, clearButton = nullptr, addButton = nullptr, shareButton = nullptr;
    HFONT normal = nullptr, smallFont = nullptr;
    HBRUSH canvas = nullptr;
    ui::Palette palette;
    ui::ResponsiveLayout viewport;
    FileShelf shelf;
    std::wstring file, problem;
    int dpi = 96;
    ~Impl() {
        if (IsWindow(window)) DestroyWindow(window);
        for (HFONT f : {normal, smallFont}) if (f) DeleteObject(f);
        if (canvas) DeleteObject(canvas);
    }
    int px(int n) const { return MulDiv(n, dpi, 96); }
    // Storage ------------------------------------------------------------------------------
    void read() {
        FILE* stream = _wfopen(file.c_str(), L"rb");
        if (!stream) return;
        std::string bytes; char buffer[4096]; std::size_t got;
        while ((got = std::fread(buffer, 1, sizeof(buffer), stream)) > 0 && bytes.size() < 4 * 1024 * 1024) bytes.append(buffer, got);
        std::fclose(stream);
        try { shelf = FileShelf::load(fromUtf8(bytes)); }
        catch (const std::exception&) { problem = L"The shelf list could not be read. It starts empty."; }
    }
    // Written beside the old list first, so a failed write never loses it.
    void save() {
        if (file.empty()) return;
        auto text = toUtf8(shelf.save());
        auto temporary = file + L".new";
        FILE* stream = _wfopen(temporary.c_str(), L"wb");
        if (!stream) throw std::runtime_error("Could not save the shelf. Check that your data folder is writable.");
        bool written = std::fwrite(text.data(), 1, text.size(), stream) == text.size();
        if (std::fclose(stream) || !written || !MoveFileExW(temporary.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            DeleteFileW(temporary.c_str());
            throw std::runtime_error("Could not save the shelf. Check free space and try again.");
        }
    }
    void forgetMissing() { if (shelf.prune([](const std::wstring& path) { return !missing(path); })) save(); }
    // Controls -----------------------------------------------------------------------------
    HWND control(const wchar_t* kind, const wchar_t* text, int id, DWORD style = 0) {
        HWND result = CreateWindowExW(0, kind, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0,
            window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
        if (!result) throw std::runtime_error("Could not create a shelf control.");
        return result;
    }
    void fonts() {
        for (HFONT f : {normal, smallFont}) if (f) DeleteObject(f);
        auto make = [&](int size) { return CreateFontW(-px(size), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI"); };
        normal = make(15); smallFont = make(13);
        for (HWND c : {intro, list, status, openButton, revealButton, removeButton, clearButton, addButton})
            SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(normal), TRUE);
        SendMessageW(hint, WM_SETFONT, reinterpret_cast<WPARAM>(smallFont), TRUE);
    }
    void theme() {
        palette = ui::Palette{}; palette.update();
        if (canvas) DeleteObject(canvas);
        canvas = CreateSolidBrush(palette.canvas);
        ListView_SetBkColor(list, palette.surface); ListView_SetTextBkColor(list, palette.surface); ListView_SetTextColor(list, palette.text);
        RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    }
    void controls() {
        intro = control(L"STATIC", L"Drop files on the notch to keep them close. Drag them from here into any app.", 0);
        list = control(WC_LISTVIEWW, L"Files on the shelf", Files, WS_TABSTOP | WS_BORDER | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_SHAREIMAGELISTS);
        ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_INFOTIP);
        SHFILEINFOW info{};
        auto icons = reinterpret_cast<HIMAGELIST>(SHGetFileInfoW(L"C:\\", 0, &info, sizeof(info), SHGFI_SYSICONINDEX | SHGFI_SMALLICON));
        if (icons) ListView_SetImageList(list, icons, LVSIL_SMALL);
        const wchar_t* names[] = {L"Name", L"Folder"};
        for (int i = 0; i < 2; ++i) {
            LVCOLUMNW column{}; column.mask = LVCF_TEXT | LVCF_WIDTH; column.cx = px(200);
            column.pszText = const_cast<wchar_t*>(names[i]); ListView_InsertColumn(list, i, &column);
        }
        auto button = [&](const wchar_t* text, int id) { return control(L"BUTTON", text, id, WS_TABSTOP | BS_OWNERDRAW); };
        openButton = button(L"Open", Open); revealButton = button(L"Show in folder", Reveal); removeButton = button(L"Remove", Remove);
        addButton = button(L"Add files...", AddFiles); shareButton = button(L"Share", Share); clearButton = button(L"Clear shelf", Clear);
        status = control(L"STATIC", L"", 0);
        hint = control(L"STATIC", L"The shelf remembers where each file is and never copies or moves it. "
            L"Enter opens, Delete removes, Ctrl+A chooses every file.", 0);
        fonts(); theme(); fill(); viewport.attach(window, [this] { layout(); });
    }
    void layout() {
        RECT r{}; GetClientRect(window, &r);
        int w = MulDiv(r.right, 96, dpi), content = w - 48;
        int hintHeight = ui::wrappedTextHeight(hint, dpi, content, 40), introHeight = ui::wrappedTextHeight(intro, dpi, content, 24);
        int listHeight = 236, top = 8 + introHeight + 12;
        viewport.begin(window, dpi, top + listHeight + 12 + 44 + 10 + 44 + 12 + 28 + 8 + hintHeight + 12);
        viewport.place(intro, 24, 8, content, introHeight);
        viewport.place(list, 24, top, content, listHeight);
        int available = px(content) - GetSystemMetrics(SM_CXVSCROLL) - 4;
        ListView_SetColumnWidth(list, 0, available * 46 / 100); ListView_SetColumnWidth(list, 1, available * 54 / 100);
        int y = top + listHeight + 12, third = (content - 24) / 3;
        viewport.place(openButton, 24, y, third, 44); viewport.place(revealButton, 36 + third, y, third, 44); viewport.place(removeButton, 48 + 2 * third, y, third, 44);
        y += 54;
        viewport.place(addButton, 24, y, third, 44); viewport.place(shareButton, 36 + third, y, third, 44); viewport.place(clearButton, 48 + 2 * third, y, third, 44);
        y += 56;
        viewport.place(status, 24, y, content, 28);
        viewport.place(hint, 24, y + 36, content, hintHeight);
        RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    }
    // Fills the list again, keeping the chosen files chosen.
    void fill(const std::vector<std::wstring>& choose = {}) {
        if (!list) return;
        SendMessageW(list, WM_SETREDRAW, FALSE, 0);
        ListView_DeleteAllItems(list);
        int index = 0;
        for (const auto& path : shelf.items()) {
            SHFILEINFOW info{};
            SHGetFileInfoW(path.c_str(), 0, &info, sizeof(info), SHGFI_SYSICONINDEX | SHGFI_SMALLICON);
            auto name = FileShelf::name(path), folder = FileShelf::folder(path);
            LVITEMW item{}; item.mask = LVIF_TEXT | LVIF_IMAGE; item.iItem = index; item.iImage = info.iIcon;
            item.pszText = const_cast<wchar_t*>(name.c_str());
            int at = ListView_InsertItem(list, &item);
            ListView_SetItemText(list, at, 1, const_cast<wchar_t*>(folder.c_str()));
            if (std::find(choose.begin(), choose.end(), path) != choose.end()) ListView_SetItemState(list, at, LVIS_SELECTED, LVIS_SELECTED);
            ++index;
        }
        if (index && ListView_GetSelectedCount(list) == 0) ListView_SetItemState(list, 0, LVIS_FOCUSED, LVIS_FOCUSED);
        SendMessageW(list, WM_SETREDRAW, TRUE, 0); InvalidateRect(list, nullptr, TRUE);
        update();
    }
    std::vector<std::wstring> chosen() const {
        std::vector<std::wstring> result;
        for (int i = ListView_GetNextItem(list, -1, LVNI_SELECTED); i >= 0; i = ListView_GetNextItem(list, i, LVNI_SELECTED))
            if (i < static_cast<int>(shelf.size())) result.push_back(shelf.items()[i]);
        return result;
    }
    void update() {
        auto enable = [](HWND c, bool on) { if ((IsWindowEnabled(c) != FALSE) != on) EnableWindow(c, on); };
        bool any = ListView_GetSelectedCount(list) > 0;
        for (HWND c : {openButton, revealButton, removeButton, shareButton}) enable(c, any);
        enable(clearButton, !shelf.empty());
        std::wstring text = !problem.empty() ? problem : shelf.empty() ? L"Nothing on the shelf yet." :
            number(shelf.size()) + (shelf.size() == 1 ? L" file on the shelf." : L" files on the shelf.");
        if (windowText(status) != text) { SetWindowTextW(status, text.c_str()); InvalidateRect(status, nullptr, TRUE); }
    }
    void say(const std::wstring& text) { problem = text; update(); }
    // Commands -----------------------------------------------------------------------------
    void open() {
        auto files = chosen();
        if (files.size() > 10) { say(L"Choose up to 10 files to open at once."); return; }
        for (const auto& path : files) {
            if (missing(path)) { shelf.remove(path); continue; }
            auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(GetAncestor(window, GA_ROOT), nullptr, path.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
            if (result <= 32) say(L"Windows could not open " + FileShelf::name(path) + L".");
        }
        if (files.size() != shelf.size()) { save(); fill(); }
    }
    // The Windows share window, as in File Explorer, for the chosen files.
    void share() {
        auto files = chosen();
        for (const auto& path : files) if (missing(path)) { say(FileShelf::name(path) + L" is no longer there."); return; }
        if (!files.empty() && !shareFiles(GetAncestor(window, GA_ROOT), files)) say(L"Windows has no way to share these files.");
    }
    void reveal() {
        auto files = chosen();
        if (files.empty()) return;
        PIDLIST_ABSOLUTE item = nullptr;
        if (FAILED(SHParseDisplayName(files.front().c_str(), nullptr, &item, 0, nullptr)) || !item) { say(L"That file is no longer there."); return; }
        HRESULT shown = SHOpenFolderAndSelectItems(item, 0, nullptr, 0);
        CoTaskMemFree(item);
        if (FAILED(shown)) say(L"Windows could not show that folder.");
    }
    void remove(bool all) {
        int first = ListView_GetNextItem(list, -1, LVNI_SELECTED);
        if (all) shelf.clear(); else for (const auto& path : chosen()) shelf.remove(path);
        save(); problem.clear(); fill();
        int count = ListView_GetItemCount(list);
        if (count) {
            int next = std::max(0, std::min(first, count - 1));
            ListView_SetItemState(list, next, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
            SetFocus(list);
        } else SetFocus(addButton);
        update();
    }
    void addFromPicker() {
        std::vector<wchar_t> buffer(65536);
        OPENFILENAMEW dialog{}; dialog.lStructSize = sizeof(dialog); dialog.hwndOwner = GetAncestor(window, GA_ROOT);
        dialog.lpstrFilter = L"All files\0*.*\0"; dialog.lpstrFile = buffer.data(); dialog.nMaxFile = static_cast<DWORD>(buffer.size());
        dialog.lpstrTitle = L"Add files to the shelf";
        dialog.Flags = OFN_EXPLORER | OFN_ALLOWMULTISELECT | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
        if (!GetOpenFileNameW(&dialog)) return;
        // One file comes as its full path. Several come as the folder, then each name.
        std::vector<std::wstring> parts;
        for (const wchar_t* p = buffer.data(); *p; p += wcslen(p) + 1) parts.push_back(p);
        std::vector<std::wstring> paths;
        if (parts.size() == 1) paths = parts;
        else for (std::size_t i = 1; i < parts.size(); ++i) paths.push_back(parts[0] + (parts[0].back() == L'\\' ? L"" : L"\\") + parts[i]);
        add(paths); SetFocus(list);
    }
    int add(const std::vector<std::wstring>& paths) {
        int usable = 0;
        for (const auto& path : paths) if (FileShelf::usable(path)) ++usable;
        shelf.add(paths); save(); problem.clear();
        std::vector<std::wstring> fresh(paths.begin(), paths.end());
        fill(fresh);
        return usable;
    }
    // Drags the chosen files out, the way Explorer does.
    void dragOut() {
        auto files = chosen();
        if (files.empty()) return;
        ItemList ids;
        for (const auto& path : files) {
            PIDLIST_ABSOLUTE item = nullptr;
            if (SUCCEEDED(SHParseDisplayName(path.c_str(), nullptr, &item, 0, nullptr)) && item) ids.items.push_back(item);
        }
        if (ids.items.empty()) { say(L"Those files are no longer there."); forgetMissing(); fill(); return; }
        IShellItemArray* items = nullptr; IDataObject* data = nullptr;
        if (SUCCEEDED(SHCreateShellItemArrayFromIDLists(static_cast<UINT>(ids.items.size()), const_cast<PCIDLIST_ABSOLUTE_ARRAY>(ids.items.data()), &items)) && items) {
            items->BindToHandler(nullptr, BHID_DataObject, IID_PPV_ARGS(&data));
            items->Release();
        }
        if (!data) { say(L"These files cannot be dragged. Use Show in folder instead."); return; }
        DWORD effect = DROPEFFECT_NONE;
        SHDoDragDrop(window, data, nullptr, DROPEFFECT_COPY | DROPEFFECT_MOVE | DROPEFFECT_LINK, &effect);
        data->Release();
        // A file moved elsewhere has a new path the shelf cannot know.
        forgetMissing(); fill(files);
    }
    void command(int id) {
        switch (id) {
        case Open: open(); break;
        case Reveal: reveal(); break;
        case Remove: remove(false); break;
        case Clear: remove(true); break;
        case AddFiles: addFromPicker(); break;
        case Share: share(); break;
        }
    }
    void drawButton(const DRAWITEMSTRUCT& item) {
        bool primary = item.CtlID == Open, disabled = (item.itemState & ODS_DISABLED) != 0, pressed = (item.itemState & ODS_SELECTED) != 0;
        COLORREF bg = disabled ? palette.disabledSurface : primary ? pressed ? palette.accentPressed : palette.accent : pressed ? palette.selected : palette.surface;
        COLORREF fg = disabled ? palette.muted : primary ? palette.accentText : palette.text;
        ui::fill(item.hDC, item.rcItem, palette.canvas);
        ui::rounded(item.hDC, item.rcItem, static_cast<float>(px(9)), bg, primary ? bg : palette.line);
        ui::label(item.hDC, windowText(item.hwndItem), item.rcItem, normal, fg, DT_CENTER);
        if (item.itemState & ODS_FOCUS) { RECT r = item.rcItem; InflateRect(&r, -px(4), -px(4)); DrawFocusRect(item.hDC, &r); }
    }
    LRESULT dispatch(UINT message, WPARAM w, LPARAM l) {
        switch (message) {
        case WM_CREATE: dpi = ui::windowDpi(window); controls(); layout(); return 0;
        case WM_SIZE: if (hint && w != SIZE_MINIMIZED) layout(); return 0;
        case WM_DPICHANGED: { dpi = HIWORD(w); fonts(); auto r = reinterpret_cast<RECT*>(l); SetWindowPos(window, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); layout(); return 0; }
        case WM_SETTINGCHANGE: case WM_THEMECHANGED: theme(); return 0;
        case WM_COMMAND: if (HIWORD(w) == BN_CLICKED) command(LOWORD(w)); return 0;
        case WM_NOTIFY: {
            auto header = reinterpret_cast<NMHDR*>(l);
            if (header->hwndFrom != list) break;
            if (header->code == LVN_ITEMCHANGED) update();
            else if (header->code == NM_DBLCLK) open();
            else if (header->code == LVN_BEGINDRAG) dragOut();
            else if (header->code == LVN_GETINFOTIPW) {
                auto tip = reinterpret_cast<NMLVGETINFOTIPW*>(l);
                if (tip->iItem >= 0 && tip->iItem < static_cast<int>(shelf.size())) lstrcpynW(tip->pszText, shelf.items()[tip->iItem].c_str(), tip->cchTextMax);
            }
            return 0; }
        case WM_DRAWITEM: drawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(l)); return TRUE;
        case WM_CTLCOLORSTATIC: { auto dc = reinterpret_cast<HDC>(w); auto c = reinterpret_cast<HWND>(l);
            SetTextColor(dc, c == status && !problem.empty() ? palette.danger : c == status || c == intro ? palette.text : palette.muted);
            SetBkColor(dc, palette.canvas); return reinterpret_cast<LRESULT>(canvas); }
        case WM_ERASEBKGND: { RECT r{}; GetClientRect(window, &r); FillRect(reinterpret_cast<HDC>(w), &r, canvas); return 1; }
        case WM_CLOSE: ui::closeTool(window); return 0;
        case WM_NCDESTROY: SetWindowLongPtrW(window, GWLP_USERDATA, 0); window = nullptr; list = nullptr; return 0;
        }
        return DefWindowProcW(window, message, w, l);
    }
    static LRESULT CALLBACK procedure(HWND hwnd, UINT message, WPARAM w, LPARAM l) {
        auto self = reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (message == WM_NCCREATE) { self = static_cast<Impl*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams); self->window = hwnd; SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self)); }
        if (!self) return DefWindowProcW(hwnd, message, w, l);
        try { return self->dispatch(message, w, l); }
        catch (const std::exception& e) {
            if (message == WM_CREATE) return -1;
            self->say(fromUtf8(e.what())); return 0;
        }
    }
};

ShelfWindow::ShelfWindow() : impl_(new Impl) {}
ShelfWindow::~ShelfWindow() = default;
void ShelfWindow::load(const std::wstring& directory) {
    impl_->file = directory + L"\\shelf.txt"; impl_->read();
}
HWND ShelfWindow::show(HWND parent) {
    auto& self = *impl_;
    try { self.forgetMissing(); } catch (const std::exception& e) { self.problem = fromUtf8(e.what()); }
    if (!IsWindow(self.window)) ui::createTool(parent, L"Perch.Shelf", L"File shelf", Impl::procedure, impl_.get());
    else self.fill(self.chosen());
    if (!self.shelf.empty()) {
        if (ListView_GetSelectedCount(self.list) == 0) ListView_SetItemState(self.list, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        self.update(); return self.list;
    }
    return self.addButton;
}
HWND ShelfWindow::handle() const { return impl_->window; }
bool ShelfWindow::translate(MSG& message) {
    auto& self = *impl_;
    if (!ui::belongsTo(self.window, message) || message.message != WM_KEYDOWN) return false;
    if (message.wParam == VK_ESCAPE) { ui::closeTool(self.window); return true; }
    if (message.hwnd != self.list) return false;
    bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    try {
        if (message.wParam == VK_RETURN) { self.open(); return true; }
        if (message.wParam == VK_DELETE) { self.remove(false); return true; }
        if (ctrl && message.wParam == 'A') { ListView_SetItemState(self.list, -1, LVIS_SELECTED, LVIS_SELECTED); return true; }
    } catch (const std::exception& e) { self.say(fromUtf8(e.what())); return true; }
    return false;
}
int ShelfWindow::add(const std::vector<std::wstring>& paths) { return impl_->add(paths); }
std::size_t ShelfWindow::count() const { return impl_->shelf.size(); }
}
