#include "clipboard_window.h"

namespace dayapp {
ClipboardWindow::ClipboardWindow(ClipHistory& history, const bool& on, Actions actions)
    : Panel(L"Perch.Clipboard", L"Clipboard history"), history_(history), on_(on), actions_(std::move(actions)) {}

void ClipboardWindow::build() {
    title_ = label(L"Clipboard history", Font::Title);
    keep_ = check(L"Keep a history of text I copy", Keep, on_);
    note_ = label(L"Kept in memory only, and gone when Perch closes. Text that password managers mark as private is skipped.", Font::Small);
    search_ = field(Search, L"Search copied text", 200);
    for (int i = 0; i < rows; ++i) {
        row_[i] = button(L"", Row + i);
        pin_[i] = button(L"Pin", Pin + i);
        remove_[i] = button(L"Remove", Remove + i);
    }
    empty_ = label(L"", Font::Small);
    clear_ = button(L"Clear all but pinned", Clear);
    status_ = label(L"", Font::Small);
    useStatus(status_);
}
int ClipboardWindow::arrange(int width) {
    bool narrow = width < 460;
    int y = 8;
    place(title_, 0, y, width, 32); y += 42;
    place(keep_, 0, y, width, 32); y += 36;
    place(note_, 0, y, width, 40); y += 48;
    place(search_, 0, y, width, 32); y += 44;
    int count = static_cast<int>(shownItems_.size());
    shown_ = count;
    if (!count) { place(empty_, 0, y, width, 40); y += 48; }
    for (int i = 0; i < count; ++i) {
        if (!narrow) {
            int buttons = 2 * 84 + 6;
            place(row_[i], 0, y, width - buttons - 10, 44);
            place(pin_[i], width - buttons, y + 4, 84, 36); place(remove_[i], width - 84, y + 4, 84, 36);
            y += 52;
        } else {
            int half = (width - 6) / 2;
            place(row_[i], 0, y, width, 44);
            place(pin_[i], 0, y + 50, half, 36); place(remove_[i], half + 6, y + 50, half, 36);
            y += 96;
        }
    }
    for (int i = 0; i < rows; ++i) for (HWND c : {row_[i], pin_[i], remove_[i]}) ShowWindow(c, i < count ? SW_SHOWNA : SW_HIDE);
    ShowWindow(empty_, count ? SW_HIDE : SW_SHOWNA);
    y += 4;
    place(clear_, 0, y, narrow ? width : 220, 36); y += 46;
    place(status_, 0, y, width, 40);
    return y + 44;
}
void ClipboardWindow::update() {
    if (!window_) return;
    setChecked(keep_, on_);
    shownItems_ = on_ ? history_.matching(windowText(search_)) : std::vector<std::size_t>();
    if (shownItems_.size() > static_cast<std::size_t>(rows)) shownItems_.resize(rows);
    if (static_cast<int>(shownItems_.size()) != shown_) relayout();
    auto now = GetTickCount64();
    for (int i = 0; i < static_cast<int>(shownItems_.size()); ++i) {
        const auto& clip = history_.items()[shownItems_[i]];
        // The window text is for screen readers; draw() shows the same in two parts.
        setText(row_[i], clipPreview(clip.text) + L", " + clipAge(clip.at, now) + (clip.pinned ? L", pinned" : L""));
        setText(pin_[i], clip.pinned ? L"Unpin" : L"Pin");
        redraw(row_[i]);
    }
    bool any = !history_.items().empty();
    setText(empty_, !on_ ? L"Turn this on to keep text you copy from now on." : !any ? L"Nothing copied yet. Copy some text and it appears here." : L"No copied text matches.");
    EnableWindow(search_, on_ && any);
    EnableWindow(clear_, on_ && any);
}
bool ClipboardWindow::draw(const DRAWITEMSTRUCT& item) {
    int i = static_cast<int>(item.CtlID) - Row;
    if (i < 0 || i >= rows || i >= static_cast<int>(shownItems_.size())) return false;
    const auto& clip = history_.items()[shownItems_[i]];
    drawButton(item, false, false, L"");
    RECT r = item.rcItem; r.left += px(14); r.right -= px(14);
    std::wstring age = clipAge(clip.at, GetTickCount64());
    RECT right = r; right.left = r.right - px(clip.pinned ? 110 : 80);
    ui::label(item.hDC, (clip.pinned ? L"Pinned \u00B7 " : L"") + age, right, font(Font::Small), palette.muted, DT_RIGHT);
    r.right = right.left - px(8);
    ui::label(item.hDC, clipPreview(clip.text), r, font(Font::Normal), (item.itemState & ODS_DISABLED) ? palette.muted : palette.text);
    return true;
}
void ClipboardWindow::command(int id, int code) {
    if (id == Search && code == EN_CHANGE) { update(); return; }
    if (code != BN_CLICKED) return;
    if (id == Keep) { actions_.turn(checked(keep_)); return; }
    if (id == Clear) { history_.clear(); say(L"Cleared. Pinned text stays."); update(); actions_.changed(); return; }
    int i = id >= Remove ? id - Remove : id >= Pin ? id - Pin : id - Row;
    if (i < 0 || i >= static_cast<int>(shownItems_.size())) return;
    std::size_t index = shownItems_[i];
    if (id >= Remove) { history_.remove(index); say(L"Removed."); }
    else if (id >= Pin) { bool pin = !history_.items()[index].pinned; history_.pin(index, pin); say(pin ? L"Pinned. Clearing keeps it." : L"Unpinned."); }
    else { actions_.copy(history_.items()[index].text); return; }
    update(); actions_.changed();
}
}
