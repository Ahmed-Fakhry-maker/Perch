#pragma once
#include "board.h"
#include "../domain/clip_history.h"
#include <functional>

namespace dayapp {
// Text copied recently: copy an entry again, pin or remove it, or search. Opt-in, memory only.
class ClipboardWindow : public ui::Board {
public:
    struct Actions {
        std::function<void(bool)> turn;                       // keeping the history on or off
        std::function<void(const std::wstring&)> copy;        // back onto the clipboard
        std::function<void()> changed;
    };
    ClipboardWindow(ClipHistory& history, const bool& on, Actions actions);
    void update();
    void report(const std::wstring& text, bool error) { say(text, error); }
private:
    enum { Keep = 1401, Search, Clear, Find, Done, Row = 1410, Pin = 1430, Remove = 1450 };
    static constexpr int slots = 3;
    ClipHistory& history_;
    const bool& on_;
    Actions actions_;
    std::vector<std::size_t> found_; // what matches, as indexes into the history
    bool searching_ = false;
    HWND keep_ = nullptr, clear_ = nullptr, search_ = nullptr, done_ = nullptr, find_ = nullptr, empty_ = nullptr, about_ = nullptr;
    HWND row_[slots]{}, pin_[slots]{}, remove_[slots]{};

    void make() override;
    Rows rows() const override;
    void compose(int from) override;
    HWND first() override { return !on_ ? keep_ : found_.empty() ? keep_ : row_[0]; }
    void opened() override { searching_ = false; if (search_) SetWindowTextW(search_, L""); scrollTo(0); update(); }
    void command(int id, int code) override;
    bool key(const MSG& message) override;

    int perPage() const { return searching_ ? slots - 1 : slots; } // the search box takes the place of one text
    int pages() const { return (static_cast<int>(found_.size()) + perPage() - 1) / perPage(); }
    const Clip* clip(int slot) const;
    void paged() override; // the names of the texts in view
    void find(bool on);
};
}
