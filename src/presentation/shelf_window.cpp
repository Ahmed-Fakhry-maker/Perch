#include "shelf_window.h"
#include "../platform/share.h"
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <windowsx.h>
#include <cstdio>

namespace dayapp {
using ui::Canvas; using ui::Icon; using ui::Type;
using Look = ui::Parts::Look;
namespace {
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
// What a file is, in a word, with a picture. Other kinds take the name Windows has for them.
struct Kind { const wchar_t* endings; const wchar_t* name; Icon icon; };
const Kind kinds[] = {
    {L".xls.xlsx.xlsm.ods.csv.", L"Spreadsheet", Icon::Table}, {L".jpg.jpeg.png.gif.bmp.webp.heic.svg.tif.tiff.ico.", L"Picture", Icon::Camera},
    {L".pdf.", L"PDF", Icon::List}, {L".doc.docx.odt.rtf.", L"Document", Icon::List}, {L".txt.md.log.", L"Text", Icon::List},
    {L".ppt.pptx.odp.", L"Slides", Icon::Window}, {L".mp4.mkv.mov.avi.webm.wmv.", L"Video", Icon::Video},
    {L".mp3.wav.flac.m4a.ogg.aac.", L"Sound", Icon::Speaker}, {L".zip.rar.7z.gz.tar.", L"Archive", Icon::Shelf}, {L".exe.msi.", L"App", Icon::Window}, {L".lnk.url.", L"Shortcut", Icon::ArrowOut}};
void describe(const std::wstring& path, std::wstring& kind, Icon& icon) {
    auto attributes = GetFileAttributesW(path.c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES && attributes & FILE_ATTRIBUTE_DIRECTORY) { kind = L"Folder"; icon = Icon::Folder; return; }
    auto name = FileShelf::name(path); auto dot = name.rfind(L'.');
    std::wstring ending = dot == std::wstring::npos ? L"" : name.substr(dot) + L"."; for (auto& c : ending) c = static_cast<wchar_t>(std::towlower(c));
    if (ending.size() > 2) for (const auto& k : kinds) if (wcsstr(k.endings, ending.c_str())) { kind = k.name; icon = k.icon; return; }
    SHFILEINFOW info{}; icon = Icon::List;
    SHGetFileInfoW(path.c_str(), FILE_ATTRIBUTE_NORMAL, &info, sizeof(info), SHGFI_TYPENAME | SHGFI_USEFILEATTRIBUTES);
    kind = info.szTypeName[0] ? info.szTypeName : L"File";
}
constexpr UINT_PTR dragId = 7;
}

ShelfWindow::ShelfWindow() : Board(L"Perch.Shelf", L"File shelf") {}
void ShelfWindow::load(const std::wstring& directory) { file_ = directory + L"\\shelf.txt"; read(); }
void ShelfWindow::read() {
    FILE* stream = _wfopen(file_.c_str(), L"rb");
    if (!stream) return;
    std::string bytes; char buffer[4096]; std::size_t got;
    while ((got = std::fread(buffer, 1, sizeof(buffer), stream)) > 0 && bytes.size() < 4 * 1024 * 1024) bytes.append(buffer, got);
    std::fclose(stream);
    try { shelf_ = FileShelf::load(fromUtf8(bytes)); }
    catch (const std::exception&) { problem_ = L"The shelf list could not be read. It starts empty."; }
}
// Written beside the old list first, so a failed write never loses it.
void ShelfWindow::save() const {
    if (file_.empty()) return;
    auto text = toUtf8(shelf_.save());
    auto temporary = file_ + L".new";
    FILE* stream = _wfopen(temporary.c_str(), L"wb");
    if (!stream) throw std::runtime_error("Could not save the shelf. Check that your data folder is writable.");
    bool written = std::fwrite(text.data(), 1, text.size(), stream) == text.size();
    if (std::fclose(stream) || !written || !MoveFileExW(temporary.c_str(), file_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temporary.c_str());
        throw std::runtime_error("Could not save the shelf. Check free space and try again.");
    }
}
void ShelfWindow::forgetMissing() { if (shelf_.prune([](const std::wstring& path) { return !missing(path); })) save(); }
void ShelfWindow::make() {
    for (int i = 0; i < slots; ++i) {
        files_[i] = parts.press(FirstFile + i, L"", [this, i](Canvas& c) {
            int at = from() * slots + i; if (at >= static_cast<int>(items_.size())) return;
            const auto& f = items_[at]; double right = c.width - 10; c.card(f.chosen);
            c.icon(f.icon, 14, 11, 20, c.accent()); c.text(f.name, 14, 45, right, Type::Small, c.text()); c.text(f.kind, 14, 65, right, Type::Small, c.muted());
        });
        SetWindowSubclass(files_[i], fileProcedure, dragId, reinterpret_cast<DWORD_PTR>(this));
    }
    open_ = parts.action(Open, L"Open", Look::Primary); share_ = parts.action(Share, L"Share", Look::Secondary);
    add_ = parts.action(AddFiles, L"Add", Look::Secondary); clear_ = parts.action(Clear, L"Clear", Look::Quiet);
    parts.tip(add_, L"Add files from a folder"); parts.tip(clear_, L"Take every file off the shelf. The files stay where they are");
    reveal_ = parts.card(Reveal, Icon::Folder, L"Show in folder"); remove_ = parts.card(Remove, Icon::Close, L"Remove from the shelf");
    all_ = parts.card(All, Icon::Check, L"Choose every file", L"Ctrl+A");
    empty_ = parts.picture(L"Nothing on the shelf yet. Drop files on the notch, or choose Add.", [](Canvas& c) {
        c.card(); c.icon(Icon::Shelf, 16, 14, 20, c.accent());
        c.text(L"Nothing on the shelf yet", 46, 13, c.width - 14, Type::Body, c.text());
        c.lines(L"Drop files on the notch to keep them close, then drag them from here into any app. They stay where they are.", 16, 45, c.width - 14, 2, 18, Type::Small, c.muted());
    });
    about_ = parts.picture(L"The shelf remembers where each file is, and never copies or moves it. Enter opens and Delete removes.", [](Canvas& c) {
        c.card(); c.icon(Icon::Info, 16, 14, 20, c.accent());
        c.text(L"Files stay in place", 46, 13, c.width - 14, Type::Body, c.text());
        c.lines(L"Drag a file into any app. Enter opens it, Delete removes it.", 16, 45, c.width - 10, 2, 18, Type::Small, c.muted());
    });
}
void ShelfWindow::compose(int from) {
    put(open_, 586, 0, 63, 44); put(share_, 657, 0, 63, 44); put(add_, 586, 52, 63, 44); put(clear_, 657, 52, 63, 44);
    int all = static_cast<int>(items_.size());
    if (!all) { put(empty_, 0, 0, 578, 96); return; }
    if (from < filePages()) { for (int i = 0; i < slots && from * slots + i < all; ++i) put(files_[i], 146.5 * i, 0, 138.5, 96); return; }
    put(reveal_, 0, 0, 200, 44); put(remove_, 0, 52, 200, 44); put(all_, 208, 0, 150, 44); put(about_, 366, 0, 212, 96);
}
HWND ShelfWindow::first() {
    int at = 0; while (at < static_cast<int>(items_.size()) && !items_[at].chosen) ++at;
    return items_.empty() ? add_ : files_[at < static_cast<int>(items_.size()) && at / slots == from() ? at % slots : 0];
}
void ShelfWindow::opened() {
    try { forgetMissing(); } catch (const std::exception& e) { problem_ = fromUtf8(e.what()); }
    auto before = chosen(); fill(before);
    if (chosen().empty() && !items_.empty()) { items_[0].chosen = true; last_ = 0; }
    scrollTo(0); refresh();
    if (!problem_.empty()) { say(problem_, true); problem_.clear(); }
}
// Fills the list again, keeping the chosen files chosen.
void ShelfWindow::fill(const std::vector<std::wstring>& choose) {
    items_.clear();
    for (const auto& path : shelf_.items()) {
        Item item{path, FileShelf::name(path), L"", Icon::List, std::find(choose.begin(), choose.end(), path) != choose.end()};
        describe(path, item.kind, item.icon); items_.push_back(item);
    }
    last_ = std::max(0, std::min(last_, static_cast<int>(items_.size()) - 1));
    if (window_) { relayout(); refresh(); }
}
std::vector<std::wstring> ShelfWindow::chosen() const {
    std::vector<std::wstring> result;
    for (const auto& item : items_) if (item.chosen) result.push_back(item.path);
    return result;
}
void ShelfWindow::refresh() {
    if (!window_) return;
    auto enable = [](HWND c, bool on) { if ((IsWindowEnabled(c) != FALSE) != on) EnableWindow(c, on); };
    int many = static_cast<int>(chosen().size());
    for (HWND c : {open_, share_, reveal_, remove_}) enable(c, many > 0);
    enable(clear_, !items_.empty()); enable(all_, many < static_cast<int>(items_.size()));
    auto count = many == 1 ? chosen()[0].substr(chosen()[0].find_last_of(L"\\/") + 1) : many ? number(many) + L" files" : L"No file chosen";
    parts.state(reveal_, count); parts.state(remove_, count);
    for (int i = 0; i < slots; ++i) {
        int at = from() * slots + i; if (at >= static_cast<int>(items_.size())) continue;
        const auto& item = items_[at];
        parts.title(files_[i], item.name + L", " + item.kind + (item.chosen ? L", chosen" : L"")); parts.tip(files_[i], item.path); parts.redraw(files_[i]);
    }
}
int ShelfWindow::slotOf(HWND control) const {
    for (int i = 0; i < slots; ++i) if (control && files_[i] == control) return i;
    return -1;
}
void ShelfWindow::choose(int index, bool toggle, bool range) {
    if (index < 0 || index >= static_cast<int>(items_.size())) return;
    if (toggle) items_[index].chosen = !items_[index].chosen;
    else for (int i = 0; i < static_cast<int>(items_.size()); ++i) items_[i].chosen = range ? i >= std::min(last_, index) && i <= std::max(last_, index) : i == index;
    if (!range) last_ = index;
    refresh();
}
void ShelfWindow::openChosen() {
    auto files = chosen();
    if (files.size() > 10) { say(L"Choose up to 10 files to open at once.", true); return; }
    bool gone = false;
    for (const auto& path : files) {
        if (missing(path)) { shelf_.remove(path); gone = true; continue; }
        auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(GetAncestor(window_, GA_ROOT), nullptr, path.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
        if (result <= 32) say(L"Windows could not open " + FileShelf::name(path) + L".", true);
    }
    if (gone) { save(); fill(files); say(L"A file is no longer there, so it left the shelf.", true); }
}
// The Windows share window, as in File Explorer, for the chosen files.
void ShelfWindow::shareChosen() {
    auto files = chosen();
    for (const auto& path : files) if (missing(path)) { say(FileShelf::name(path) + L" is no longer there.", true); return; }
    if (!files.empty() && !shareFiles(GetAncestor(window_, GA_ROOT), files)) say(L"Windows has no way to share these files.", true);
}
void ShelfWindow::revealChosen() {
    auto files = chosen();
    if (files.empty()) return;
    PIDLIST_ABSOLUTE item = nullptr;
    if (FAILED(SHParseDisplayName(files.front().c_str(), nullptr, &item, 0, nullptr)) || !item) { say(L"That file is no longer there.", true); return; }
    HRESULT shown = SHOpenFolderAndSelectItems(item, 0, nullptr, 0);
    CoTaskMemFree(item);
    if (FAILED(shown)) say(L"Windows could not show that folder.", true);
}
void ShelfWindow::removeChosen(bool all) {
    int next = 0; while (next < static_cast<int>(items_.size()) && !items_[next].chosen) ++next;
    if (all) shelf_.clear(); else for (const auto& path : chosen()) shelf_.remove(path);
    save(); fill({});
    if (items_.empty()) { SetFocus(add_); return; }
    next = std::min(next, static_cast<int>(items_.size()) - 1); choose(next, false, false); scrollTo(next / slots); refresh(); SetFocus(files_[next % slots]);
}
void ShelfWindow::addFromPicker() {
    std::vector<wchar_t> buffer(65536);
    OPENFILENAMEW dialog{}; dialog.lStructSize = sizeof(dialog); dialog.hwndOwner = GetAncestor(window_, GA_ROOT);
    dialog.lpstrFilter = L"All files\0*.*\0"; dialog.lpstrFile = buffer.data(); dialog.nMaxFile = static_cast<DWORD>(buffer.size());
    dialog.lpstrTitle = L"Add files to the shelf";
    dialog.Flags = OFN_EXPLORER | OFN_ALLOWMULTISELECT | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
    if (!GetOpenFileNameW(&dialog)) return;
    // One file comes as its full path. Several come as the folder, then each name.
    std::vector<std::wstring> names;
    for (const wchar_t* p = buffer.data(); *p; p += wcslen(p) + 1) names.push_back(p);
    std::vector<std::wstring> paths;
    if (names.size() == 1) paths = names;
    else for (std::size_t i = 1; i < names.size(); ++i) paths.push_back(names[0] + (names[0].back() == L'\\' ? L"" : L"\\") + names[i]);
    add(paths); SetFocus(first());
}
int ShelfWindow::add(const std::vector<std::wstring>& paths) {
    int usable = 0;
    for (const auto& path : paths) if (FileShelf::usable(path)) ++usable;
    shelf_.add(paths); save(); fill(paths);
    if (window_) { scrollTo(0); refresh(); }
    return usable;
}
// Drags the chosen files out, the way Explorer does.
void ShelfWindow::dragOut() {
    auto files = chosen();
    std::vector<PIDLIST_ABSOLUTE> ids;
    for (const auto& path : files) {
        PIDLIST_ABSOLUTE item = nullptr;
        if (SUCCEEDED(SHParseDisplayName(path.c_str(), nullptr, &item, 0, nullptr)) && item) ids.push_back(item);
    }
    if (ids.empty()) { forgetMissing(); fill({}); say(L"Those files are no longer there.", true); return; }
    IShellItemArray* items = nullptr; IDataObject* data = nullptr;
    if (SUCCEEDED(SHCreateShellItemArrayFromIDLists(static_cast<UINT>(ids.size()), const_cast<PCIDLIST_ABSOLUTE_ARRAY>(ids.data()), &items)) && items) {
        items->BindToHandler(nullptr, BHID_DataObject, IID_PPV_ARGS(&data));
        items->Release();
    }
    for (auto item : ids) CoTaskMemFree(item);
    if (!data) { say(L"These files cannot be dragged. Use Show in folder instead.", true); return; }
    DWORD effect = DROPEFFECT_NONE;
    SHDoDragDrop(window_, data, nullptr, DROPEFFECT_COPY | DROPEFFECT_MOVE | DROPEFFECT_LINK, &effect);
    data->Release();
    // A file moved elsewhere has a new path the shelf cannot know.
    forgetMissing(); fill(files);
}
// A press that moves is a drag. The files that are chosen go together; another file goes alone.
LRESULT CALLBACK ShelfWindow::fileProcedure(HWND control, UINT message, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data) {
    auto self = reinterpret_cast<ShelfWindow*>(data); POINT at{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
    if (message == WM_LBUTTONDOWN) self->pressed_ = at;
    if (message == WM_MOUSEMOVE && w & MK_LBUTTON && GetCapture() == control && !self->dragging_ &&
        (std::abs(at.x - self->pressed_.x) > GetSystemMetrics(SM_CXDRAG) || std::abs(at.y - self->pressed_.y) > GetSystemMetrics(SM_CYDRAG))) {
        int index = self->from() * slots + self->slotOf(control);
        ReleaseCapture(); self->dragging_ = true;
        try {
            if (index < static_cast<int>(self->items_.size())) { if (!self->items_[index].chosen) self->choose(index, false, false); self->dragOut(); }
        } catch (const std::exception& e) { self->say(fromUtf8(e.what()), true); }
        self->dragging_ = false; return 0;
    }
    if (message == WM_NCDESTROY) RemoveWindowSubclass(control, fileProcedure, dragId);
    return DefSubclassProc(control, message, w, l);
}
void ShelfWindow::command(int id, int code) {
    if (id >= FirstFile && id < FirstFile + slots) {
        int index = from() * slots + id - FirstFile;
        if (code == BN_DOUBLECLICKED) { choose(index, false, false); openChosen(); }
        else if (code == BN_CLICKED) choose(index, GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_SPACE) < 0, GetKeyState(VK_SHIFT) < 0);
        return;
    }
    if (code != BN_CLICKED) return;
    switch (id) {
    case Open: openChosen(); break;
    case Reveal: revealChosen(); break;
    case Remove: removeChosen(false); break;
    case Clear: removeChosen(true); break;
    case AddFiles: addFromPicker(); break;
    case Share: shareChosen(); break;
    case All: for (auto& item : items_) item.chosen = true; refresh(); break;
    }
}
bool ShelfWindow::key(const MSG& message) {
    int slot = slotOf(GetFocus());
    if (message.wParam == 'A' && GetKeyState(VK_CONTROL) < 0) { run(All); return true; }
    if (slot >= 0) {
        int index = from() * slots + slot, all = static_cast<int>(items_.size());
        if (message.wParam == VK_RETURN) { if (chosen().empty()) choose(index, false, false); run(Open); return true; }
        if (message.wParam == VK_DELETE) { if (chosen().empty()) choose(index, false, false); run(Remove); return true; }
        int next = message.wParam == VK_LEFT ? index - 1 : message.wParam == VK_RIGHT ? index + 1 : -1;
        if (next >= 0 && next < all) {
            if (next / slots != from()) scrollTo(next / slots);
            if (GetKeyState(VK_CONTROL) >= 0) choose(next, false, GetKeyState(VK_SHIFT) < 0); // with Ctrl only the focus moves; Space chooses
            refresh(); SetFocus(files_[next % slots]); return true;
        }
        if (message.wParam == VK_LEFT || message.wParam == VK_RIGHT) return true;
    }
    return Board::key(message);
}
}
