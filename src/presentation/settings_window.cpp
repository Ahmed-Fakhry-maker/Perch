#include "settings_window.h"
#include "logo.h"
#include <cwctype>

namespace dayapp {
using ui::Canvas; using ui::Icon; using ui::Type;
using Look = ui::Parts::Look;
SettingsWindow::SettingsWindow(const wchar_t* className, const wchar_t* title, int columns, std::vector<SettingItem> items, std::function<States()> read, std::function<void(int, int)> change)
    : Board(className, title), columns_(columns), items_(std::move(items)), read_(std::move(read)), change_(std::move(change)) {}
void SettingsWindow::make() {
    bool options = false;
    for (const auto& i : items_) {
        HWND c = nullptr;
        switch (i.kind) {
        case SettingItem::Option: c = parts.option(i.id, i.icon, i.title, false, !options); options = true; break;
        case SettingItem::Toggle: c = parts.toggle(i.id, i.icon, i.title, false); break;
        case SettingItem::Choice: c = parts.choice(i.id, i.icon, i.title, i.items, 0, true); break;
        default: c = parts.card(i.id, i.icon, i.title, L"", false, i.kind == SettingItem::Danger);
        }
        if (!i.tip.empty()) parts.tip(c, i.tip);
        cards_.push_back(c);
    }
}
void SettingsWindow::compose(int from) {
    double width = (720. - 8 * (columns_ - 1)) / columns_;
    for (int i = 0; i < inView() && from * inView() + i < static_cast<int>(cards_.size()); ++i)
        put(cards_[from * inView() + i], (width + 8) * (i % columns_), 52 * (i / columns_), width, 44);
}
HWND SettingsWindow::first() {
    for (std::size_t i = 0; i < items_.size(); ++i) if (items_[i].kind != SettingItem::Option || ui::Parts::on(cards_[i])) if (IsWindowEnabled(cards_[i])) return cards_[i];
    return window_;
}
void SettingsWindow::focus(int id) {
    for (std::size_t i = 0; window_ && i < items_.size(); ++i) if (items_[i].id == id) { scrollTo(static_cast<int>(i) / inView()); SetFocus(cards_[i]); }
}
void SettingsWindow::update() {
    if (!window_) return;
    auto states = read_();
    for (std::size_t i = 0; i < items_.size(); ++i) {
        HWND c = cards_[i]; const auto& s = states[items_[i].id];
        switch (items_[i].kind) {
        case SettingItem::Option: if (s.on) parts.choose(c); break;
        case SettingItem::Toggle: parts.turn(c, s.on); break;
        case SettingItem::Choice: if (selected(c) != s.choice) SendMessageW(c, CB_SETCURSEL, s.choice, 0); parts.redraw(c); break;
        default: parts.state(c, s.line);
        }
        if ((IsWindowEnabled(c) != FALSE) != s.enabled) { if (!s.enabled && GetFocus() == c) SetFocus(window_); EnableWindow(c, s.enabled); }
    }
}
void SettingsWindow::command(int id, int code) {
    for (std::size_t i = 0; i < items_.size(); ++i) {
        if (items_[i].id != id) continue;
        bool list = items_[i].kind == SettingItem::Choice;
        if (code != (list ? CBN_SELCHANGE : BN_CLICKED)) return;
        try { change_(id, list ? selected(cards_[i]) : 0); } catch (...) { update(); throw; } // show what is still set
        update(); return;
    }
}

namespace {
struct Key { const wchar_t* name; const wchar_t* keys; };
const Key keys[] = {
    {L"Find anything", L"Ctrl+K"}, {L"New task", L"Ctrl+N"}, {L"Undo", L"Ctrl+Z"},
    {L"Quick capture", L"Ctrl+Shift+N"}, {L"Stopwatch", L"Ctrl+Shift+T"}, {L"Go back", L"Esc"},
    {L"Add the typed task", L"Enter"}, {L"Add it with details", L"Ctrl+Enter"}, {L"Move between tasks", L"Up, Down"}, {L"Open the task", L"Enter or F2"},
    {L"Complete or reopen", L"Space"}, {L"Mark as important", L"Ctrl+S"}, {L"Delete the task", L"Delete"}, {L"More tasks", L"Page Up, Page Down"},
    {L"First reminder card", L"Ctrl+Shift+R"}, {L"Click through the notch", L"Ctrl, while closed"}};
constexpr int basics = 6, page = 8, all = static_cast<int>(sizeof(keys) / sizeof(keys[0]));
const wchar_t* phrases = L"\"Meeting tomorrow at 3pm #important\" sets the time and the star, in English and Arabic.";
}
void AboutWindow::make() {
    about_ = parts.picture(L"Perch 2.0, a quiet place for what's next", [this](Canvas& c) {
        c.card(); COLORREF surface = ui::blend(c.p.field, c.p.raised, 0);
        ui::brandMark(c.dc, static_cast<float>(px(14)), static_cast<float>(px(11)), static_cast<float>(px(26)), c.accent(), surface, 0);
        c.text(L"Perch 2.0", 50, 12, c.width - 14, Type::Large, c.text());
        c.text(L"A quiet place for", 14, 48, c.width - 14, Type::Small, c.muted()); c.text(L"what's next", 14, 66, c.width - 14, Type::Small, c.muted());
    });
    for (const auto& k : keys) keys_.push_back(parts.picture(std::wstring(k.name) + L", " + k.keys, [k](Canvas& c) {
        c.card(false, ui::compact::rowRadius); c.text(k.name, 14, 5, c.width - 8, Type::Small, c.text()); c.text(k.keys, 14, 22, c.width - 8, Type::Small, c.accent());
    }));
    phrases_ = parts.picture(std::wstring(L"Type it your way. ") + phrases, [](Canvas& c) {
        c.card(); c.icon(Icon::Capture, 14, 13, 18, c.accent()); c.text(L"Type it your way", 42, 13, c.width - 8, Type::SmallStrong, c.text());
        c.lines(phrases, 14, 38, c.width - 12, 3, 17, Type::Small, c.muted());
    });
    place_ = parts.picture(L"Only on this computer. No account, no tracking. Your tasks are in " + directory_, [this](Canvas& c) {
        c.card(); c.icon(Icon::Folder, 14, 13, 18, c.accent()); c.text(L"Only on this computer", 42, 13, c.width - 8, Type::SmallStrong, c.text());
        c.text(L"No account, no tracking. Your tasks are in", 14, 44, c.width - 12, Type::Small, c.muted()); c.text(directory_, 14, 62, c.width - 12, Type::Small, c.muted());
    });
    parts.tip(place_, directory_);
}
void AboutWindow::compose(int from) {
    if (!from) {
        put(about_, 0, 0, 228, 96);
        for (int i = 0; i < basics; ++i) put(keys_[i], 236 + 164 * (i % 3), 52 * (i / 3), 156, 44);
        return;
    }
    if (from == 1) { for (int i = 0; i < page; ++i) put(keys_[basics + i], 182 * (i % 4), 52 * (i / 4), 174, 44); return; }
    for (int i = basics + page; i < all; ++i) put(keys_[i], 0, 52 * (i - basics - page), 174, 44);
    put(phrases_, 182, 0, 265, 96); put(place_, 455, 0, 265, 96);
}

void ExitQuestion::prepare(Losses losses) { losses_ = std::move(losses); describe(); }
void ExitQuestion::make() {
    card_ = parts.picture(L"", [this](Canvas& c) {
        c.card(); c.icon(Icon::Alert, 17, 14, 20, c.p.important);
        c.text(heading(), 50, 14, c.width - 14, Type::Strong, c.text());
        c.text(effect(), 50, 42, c.width - 10, Type::Small, c.muted()); c.text(saved(), 50, 62, c.width - 10, Type::Small, losses_.unsaved ? c.p.important : c.accent());
    });
    stay_ = parts.action(Stay, L"Keep Perch open", Look::Primary); leave_ = parts.action(Leave, L"Exit and stop them", Look::Danger);
}
void ExitQuestion::compose(int) { put(card_, 0, 0, 512, 96); put(stay_, 520, 0, 200, 44); put(leave_, 520, 52, 200, 44); }
std::wstring ExitQuestion::heading() const {
    const auto& r = losses_.running;
    if (r.empty()) return losses_.scheduled.empty() ? L"A task is not saved" : L"A " + losses_.scheduled + L" is scheduled";
    std::wstring text;
    for (std::size_t i = 0; i < r.size(); ++i) text += (!i ? L"" : i + 1 == r.size() ? L" and " : L", ") + r[i];
    text[0] = static_cast<wchar_t>(std::towupper(text[0]));
    bool several = r.size() > 1 || (r[0][0] >= L'0' && r[0][0] <= L'9');
    return text + (several ? L" are running" : L" is running");
}
std::wstring ExitQuestion::effect() const {
    const auto& r = losses_.running; std::wstring stops = r.empty() ? losses_.scheduled.empty() ? L"" : L"Exiting cancels it. " : losses_.scheduled.empty() ? L"Exiting stops them. " : L"Exiting stops them and cancels the " + losses_.scheduled + L". ";
    if (r.size() == 1 && losses_.scheduled.empty() && !(r[0][0] >= L'0' && r[0][0] <= L'9')) stops = L"Exiting stops it. ";
    return stops + L"Reminders stay quiet until you open Perch again.";
}
std::wstring ExitQuestion::saved() const { return losses_.unsaved ? L"The task you are editing is not saved." : L"Your tasks are saved."; }
void ExitQuestion::describe() {
    if (!window_) return;
    parts.title(card_, heading() + L". " + effect() + L" " + saved()); parts.redraw(card_);
    parts.title(leave_, losses_.running.empty() ? losses_.scheduled.empty() ? L"Exit without saving" : L"Exit and cancel it" : effect().find(L"stops it") != std::wstring::npos ? L"Exit and stop it" : L"Exit and stop them");
}
void ExitQuestion::command(int id, int code) {
    if (code != BN_CLICKED) return;
    if (id == Stay) SendMessageW(window_, WM_CLOSE, 0, 0); else if (id == Leave) exit_();
}
}
