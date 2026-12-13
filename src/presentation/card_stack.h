#pragma once
#include "../platform/windows_util.h"
#include <functional>
#include <memory>
#include <vector>

namespace dayapp {
// Small notification cards in the bottom corner. They never take focus and never block
// each other, the workspace, or a later alert.
struct Card {
    std::wstring key;       // one card per key
    std::wstring heading, title, body;
    std::vector<std::wstring> actions; // first is the primary action; at most three
    std::function<void(int)> chosen;   // action index, or -1 when dismissed with Escape
    bool urgent=false;      // plays the standard Windows notification sound
    std::uint64_t expiresAt=0; // GetTickCount64 value; zero stays until answered
};
class CardStack {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    static constexpr int capacity=4;
    CardStack();
    ~CardStack();
    // Returns false when the stack is full or Windows could not show the card.
    bool show(Card card);
    bool contains(const std::wstring& key) const;
    int count() const;
    void close(const std::wstring& key);
    // Closes cards whose key starts with prefix and is not listed.
    void keepOnly(const std::wstring& prefix,const std::vector<std::wstring>& keys);
    void expire(std::uint64_t now);
    bool focusFirst();
    bool translate(MSG& message);
    void clear();
};
}
