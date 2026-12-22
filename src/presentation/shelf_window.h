#pragma once
#include "../platform/windows_util.h"
#include <memory>
#include <string>
#include <vector>

namespace dayapp {
// Files dropped on the notch, listed so they can be opened, shown in their folder or dragged out again.
class ShelfWindow {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    ShelfWindow();
    ~ShelfWindow();
    // Reads the shelf kept in the data folder. A missing file is an empty shelf.
    void load(const std::wstring& directory);
    // Creates the panel inside parent when needed. Returns the control that should have the keyboard.
    HWND show(HWND parent);
    HWND handle() const;
    bool translate(MSG& message);
    // Keeps these files and saves the shelf. Returns how many were full paths.
    int add(const std::vector<std::wstring>& paths);
    std::size_t count() const;
};
}
