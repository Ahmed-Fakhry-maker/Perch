#pragma once
#include "panel.h"
#include "../domain/clip_history.h"
#include <functional>

namespace dayapp {
// Text copied recently: search it, copy an entry again, pin or remove it. Opt-in, memory only.
class ClipboardWindow : public ui::Panel {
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
    enum { Keep = 1401, Search, Clear, Row = 1410, Pin = 1430, Remove = 1450 };
    static constexpr int rows = 10;
    ClipHistory& history_;
    const bool& on_;
    Actions actions_;
    std::vector<std::size_t> shownItems_; // history indexes of the rows
    HWND title_ = nullptr, keep_ = nullptr, note_ = nullptr, search_ = nullptr, empty_ = nullptr, clear_ = nullptr, status_ = nullptr;
    HWND row_[rows]{}, pin_[rows]{}, remove_[rows]{};
    int shown_ = -1;

    void build() override;
    int arrange(int width) override;
    HWND first() override { return on_ && !history_.items().empty() ? search_ : keep_; }
    void opened() override { update(); }
    void command(int id, int code) override;
    bool draw(const DRAWITEMSTRUCT& item) override;
};
}
