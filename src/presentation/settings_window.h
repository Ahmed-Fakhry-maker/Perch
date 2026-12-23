#pragma once
#include "board.h"
#include <functional>
#include <map>

namespace dayapp {
// One card on a settings screen, and what it shows now. The id is what `change` is told.
struct SettingItem {
    enum Kind { Option, Toggle, Choice, Card, Danger } kind;
    int id; ui::Icon icon; std::wstring title, tip; std::vector<std::wstring> items;
    SettingItem(Kind k, int i, ui::Icon picture, std::wstring name, std::wstring hint = L"", std::vector<std::wstring> choices = {})
        : kind(k), id(i), icon(picture), title(std::move(name)), tip(std::move(hint)), items(std::move(choices)) {}
};
struct SettingState { bool on = false, enabled = true; int choice = 0; std::wstring line; };

// A settings screen: cards in two rows, on as many pages as they need. The settings themselves belong to whoever makes it.
class SettingsWindow : public ui::Board {
public:
    using States = std::map<int, SettingState>;
    SettingsWindow(const wchar_t* className, const wchar_t* title, int columns, std::vector<SettingItem> items, std::function<States()> read, std::function<void(int id, int choice)> change);
    void update();
    void report(const std::wstring& text, bool error) { if (visible()) say(text, error); }
    void focus(int id); // with its page in view
private:
    int columns_;
    std::vector<SettingItem> items_;
    std::vector<HWND> cards_;
    std::function<States()> read_;
    std::function<void(int, int)> change_;

    int inView() const { return columns_ * 2; }
    void make() override;
    Rows rows() const override { return {ui::compact::pages(static_cast<int>(items_.size()), inView()), 1}; }
    void compose(int from) override;
    HWND first() override;
    void opened() override { scrollTo(0); update(); }
    void command(int id, int code) override;
};
// Perch's version, its keyboard shortcuts, and where the tasks are.
class AboutWindow : public ui::Board {
public:
    explicit AboutWindow(std::wstring directory) : Board(L"Perch.About", L"About"), directory_(std::move(directory)) {}
private:
    std::wstring directory_;
    HWND about_ = nullptr, phrases_ = nullptr, place_ = nullptr;
    std::vector<HWND> keys_;
    void make() override;
    Rows rows() const override { return {3, 1}; }
    void compose(int from) override;
    HWND first() override { return window_; }
    void opened() override { scrollTo(0); }
};
// Asks before Perch closes, when that would stop or lose something.
class ExitQuestion : public ui::Board {
public:
    struct Losses {
        std::vector<std::wstring> running;  // "a focus session", "2 timers"
        std::wstring scheduled;             // "shutdown" or "restart"
        bool unsaved = false;               // the task in the editor
        bool any() const { return !running.empty() || !scheduled.empty() || unsaved; }
    };
    explicit ExitQuestion(std::function<void()> exit) : Board(L"Perch.Exit", L"Exit Perch?"), exit_(std::move(exit)) {}
    void prepare(Losses losses);
private:
    enum { Stay = 1901, Leave };
    std::function<void()> exit_;
    Losses losses_;
    HWND card_ = nullptr, stay_ = nullptr, leave_ = nullptr;
    void make() override;
    void compose(int from) override;
    HWND first() override { return stay_; }
    void opened() override { describe(); }
    void command(int id, int code) override;
    void describe();
    std::wstring heading() const, effect() const, saved() const;
};
}
