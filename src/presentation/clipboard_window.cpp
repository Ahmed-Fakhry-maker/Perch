#include "clipboard_window.h"

namespace dayapp {
using ui::Canvas; using ui::Icon; using ui::Type;
using Look = ui::Parts::Look;
ClipboardWindow::ClipboardWindow(ClipHistory& history, const bool& on, Actions actions)
    : Board(L"Perch.Clipboard", L"Clipboard history"), history_(history), on_(on), actions_(std::move(actions)) {}

void ClipboardWindow::make() {
    search_ = parts.field(Search, L"Search copied text", L"Search copied text", 200);
    done_ = parts.action(Done, L"Show everything", Look::Secondary);
    for (int i = 0; i < slots; ++i) { // the small buttons come first, so they lie on top of the text
        pin_[i] = parts.headerButton(Pin + i, Icon::Pin, L"Pin", true);
        remove_[i] = parts.headerButton(Remove + i, Icon::Close, L"Remove", true);
        row_[i] = parts.press(Row + i, L"", [this, i](Canvas& c) {
            auto item = clip(i); if (!item) return;
            c.card(); c.lines(clipPreview(item->text), 14, 11, c.width - 12, 2, 18, Type::Small, c.text());
            c.text(item->pinned ? L"Pinned" : clipAge(item->at, GetTickCount64()), 14, 66, c.width - 78, Type::Small, item->pinned ? c.accent() : c.muted());
        });
    }
    keep_ = parts.toggle(Keep, Icon::KeepClipboard, L"Keep history", on_);
    clear_ = parts.action(Clear, L"Clear all but pinned", Look::Secondary);
    find_ = parts.card(Find, Icon::Search, L"Search", L"All copied text");
    empty_ = parts.picture(L"", [this](Canvas& c) {
        c.card(); c.icon(on_ ? Icon::Clipboard : Icon::KeepClipboard, 16, 14, 20, c.accent());
        bool any = !history_.items().empty();
        c.text(!on_ ? L"Keep text you copy" : any ? L"No copied text matches" : L"Nothing copied yet", 46, 13, c.width - 14, Type::Body, c.text());
        c.lines(!on_ ? L"Turn this on to find what you copied before. It stays in memory only, and is gone when Perch closes. Private text from password managers is skipped."
            : any ? L"Try fewer letters or another word." : L"Copy some text and it appears here.", 16, 45, c.width - 14, 2, 18, Type::Small, c.muted());
    });
    about_ = parts.picture(L"Kept in memory only, and gone when Perch closes. Text that password managers mark as private is skipped.", [](Canvas& c) {
        c.card(); c.icon(Icon::Info, 16, 14, 20, c.accent());
        c.text(L"Kept in memory only", 46, 13, c.width - 14, Type::Body, c.text());
        c.lines(L"It is gone when Perch closes. Text that password managers mark as private is skipped.", 16, 45, c.width - 14, 2, 18, Type::Small, c.muted());
    });
}
ui::Board::Rows ClipboardWindow::rows() const {
    if (!on_ || history_.items().empty()) return {1, 1};
    return {std::max(1, pages()) + (searching_ ? 0 : 1), 1};
}
const Clip* ClipboardWindow::clip(int slot) const {
    std::size_t at = static_cast<std::size_t>(from() * perPage() + slot);
    return slot < perPage() && at < found_.size() && found_[at] < history_.items().size() ? &history_.items()[found_[at]] : nullptr;
}
void ClipboardWindow::compose(int from) {
    put(keep_, 564, 0, 156, 44); put(clear_, 564, 52, 156, 44);
    double left = searching_ ? 188 : 0;
    if (searching_) { put(search_, 0, 0, 180, 44); put(done_, 0, 52, 180, 44); }
    if (found_.empty()) { put(empty_, left, 0, 556 - left, 96); return; }
    if (from >= pages()) { put(find_, 0, 0, 180, 44); put(about_, 188, 0, 368, 96); return; }
    for (int i = 0; i < perPage() && from * perPage() + i < static_cast<int>(found_.size()); ++i) {
        double x = left + 188 * i;
        put(row_[i], x, 0, 180, 96); put(remove_[i], x + 112, 60, 32, 32); put(pin_[i], x + 144, 60, 32, 32);
    }
}
void ClipboardWindow::paged() {
    auto now = GetTickCount64();
    for (int i = 0; i < slots; ++i) if (auto item = clip(i)) {
        parts.title(row_[i], clipPreview(item->text) + L", " + clipAge(item->at, now) + (item->pinned ? L", pinned" : L""));
        parts.title(pin_[i], item->pinned ? L"Unpin" : L"Pin"); parts.state(pin_[i], L"", item->pinned); parts.redraw(row_[i]);
    }
}
void ClipboardWindow::update() {
    if (!window_) return;
    parts.turn(keep_, on_);
    if (!on_ || history_.items().empty()) searching_ = false;
    found_ = on_ ? history_.matching(searching_ ? windowText(search_) : L"") : std::vector<std::size_t>();
    bool any = !history_.items().empty();
    parts.title(empty_, !on_ ? L"Turn this on to keep text you copy from now on. It stays in memory only." : !any ? L"Nothing copied yet. Copy some text and it appears here." : L"No copied text matches.");
    parts.redraw(empty_); relayout();
    EnableWindow(clear_, on_ && any);
}
void ClipboardWindow::find(bool on) {
    if (!on_ || history_.items().empty()) return;
    searching_ = on; SetWindowTextW(search_, L""); scrollTo(0); update(); SetFocus(on ? search_ : first());
}
void ClipboardWindow::command(int id, int code) {
    if (id == Search && code == EN_CHANGE) { if (searching_) { scrollTo(0); update(); } return; }
    if (code != BN_CLICKED) return;
    if (id == Keep) { actions_.turn(ui::Parts::on(keep_)); return; }
    if (id == Find || id == Done) { find(id == Find); return; }
    if (id == Clear) { history_.clear(); say(L"Cleared. Pinned text stays."); update(); actions_.changed(); return; }
    int i = id >= Remove ? id - Remove : id >= Pin ? id - Pin : id - Row;
    if (i < 0 || i >= slots || !clip(i)) return;
    std::size_t index = found_[from() * perPage() + i];
    if (id >= Remove) { history_.remove(index); say(L"Removed."); }
    else if (id >= Pin) { bool pin = !history_.items()[index].pinned; history_.pin(index, pin); say(pin ? L"Pinned. Clearing keeps it." : L"Unpinned."); }
    else { actions_.copy(history_.items()[index].text); return; }
    update(); actions_.changed();
}
bool ClipboardWindow::key(const MSG& message) {
    if (message.wParam == VK_ESCAPE && searching_) { find(false); return true; }
    if (message.wParam == VK_DOWN && GetFocus() == search_ && !found_.empty()) { SetFocus(row_[0]); return true; }
    int slot = -1; for (int i = 0; i < slots; ++i) if (GetFocus() == row_[i]) slot = i;
    if (slot >= 0) {
        if (message.wParam == VK_DELETE) { run(Remove + slot); return true; }
        int next = message.wParam == VK_LEFT ? slot - 1 : message.wParam == VK_RIGHT ? slot + 1 : slot;
        if (next != slot) {
            if (next < 0 && from()) { scrollTo(from() - 1); SetFocus(row_[perPage() - 1]); }
            else if (next >= perPage() && from() + 1 < pages()) { scrollTo(from() + 1); SetFocus(row_[0]); }
            else if (next >= 0 && clip(next)) SetFocus(row_[next]);
            return true;
        }
    }
    return Board::key(message);
}
}
