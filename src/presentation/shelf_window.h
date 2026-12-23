#pragma once
#include "board.h"
#include "../domain/file_shelf.h"

namespace dayapp {
// Files dropped on the notch, to open, share, show in their folder or drag out again. Only their paths are kept.
class ShelfWindow : public ui::Board {
public:
    ShelfWindow();
    // Reads the shelf kept in the data folder. A missing file is an empty shelf.
    void load(const std::wstring& directory);
    // Keeps these files and saves the shelf. Returns how many were full paths.
    int add(const std::vector<std::wstring>& paths);
    std::size_t count() const { return shelf_.size(); }
private:
    enum { Open = 1002, Reveal, Remove, Clear, AddFiles, Share, All, FirstFile = 1010 };
    static constexpr int slots = 4;
    struct Item { std::wstring path, name, kind; ui::Icon icon; bool chosen; };
    FileShelf shelf_;
    std::vector<Item> items_;       // the shelf as it is shown
    std::wstring file_, problem_;
    int last_ = 0;                  // the file chosen last, where a range starts
    POINT pressed_{}; bool dragging_ = false;
    HWND files_[slots]{}, open_ = nullptr, share_ = nullptr, add_ = nullptr, clear_ = nullptr;
    HWND reveal_ = nullptr, remove_ = nullptr, all_ = nullptr, empty_ = nullptr, about_ = nullptr;

    void make() override;
    Rows rows() const override { return {items_.empty() ? 1 : filePages() + 1, 1}; }
    void compose(int from) override;
    HWND first() override;
    void opened() override;
    void command(int id, int code) override;
    bool key(const MSG& message) override;

    int filePages() const { return (static_cast<int>(items_.size()) + slots - 1) / slots; }
    int slotOf(HWND control) const;
    void read();
    void save() const;
    void forgetMissing();
    void fill(const std::vector<std::wstring>& choose); // from the shelf, with these chosen
    void paged() override { refresh(); }
    void refresh();
    std::vector<std::wstring> chosen() const;
    void choose(int index, bool toggle, bool range);
    void openChosen();
    void shareChosen();
    void revealChosen();
    void removeChosen(bool all);
    void addFromPicker();
    void dragOut();
    static LRESULT CALLBACK fileProcedure(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
};
}
