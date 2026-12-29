#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

// Sizes of the compact notch, in DIPs, from the "Perch compact" design: one header row and one 96 px content row.
// Plain arithmetic with no windows, so the rules can be tested on their own.
namespace dayapp { namespace ui { namespace compact {
constexpr int notchWidth = 760, notchHeight = 164, shortHeight = 144;
constexpr int inset = 20, shoulder = 14, bottomRadius = 24;
constexpr int headerHeight = 36, contentHeight = 96, gap = 8;
constexpr int rowHeight = 44, rowStep = rowHeight + gap;           // setting cards, two to a column
constexpr int headerButton = 36, headerButtonStep = 40, headerIcon = 20;
constexpr int tabTop = 2, tabHeight = 32, tabPadding = 12, tabGap = 2;
constexpr int categoryText = 34, categoryGap = 4, categoryStart = 38; // a tab with an 18 px icon at x 10
constexpr int toolTitle = 44, trackWidth = 4, trackHeight = 92, trackX = 714;
constexpr int cardRadius = 14, rowRadius = 12, partRadius = 10;

// Where the notch's rows sit. Everything inside is `inset` from the sides.
struct Frame { int width, height, headerY, contentY; int inner() const { return width - 2 * inset; } };
// At most a fifth of the screen's height: 164, or 144 with tighter margins where a fifth is less than 164.
// Narrow screens keep the shoulders and a margin of `inset` on both sides.
inline Frame frame(int screenWidth, int screenHeight) {
    int width = std::min(notchWidth, std::max(2 * inset + headerButton, screenWidth - 2 * (shoulder + inset)));
    return screenHeight >= 5 * notchHeight ? Frame{width, notchHeight, 8, 52} : Frame{width, shortHeight, 2, 40};
}

struct Span { int x, width; int right() const { return x + width; } };
// One of `count` equal columns, covering `span` of them. Gaps are exact; widths differ by at most one.
inline Span column(int total, int count, int index, int span = 1, int space = gap) {
    count = std::max(1, count);
    auto edge = [&](int i) { return static_cast<int>(std::lround(static_cast<double>(i) * (total + space) / count)); };
    return {edge(index), std::max(1, edge(index + span) - space - edge(index))};
}
inline int row(int index) { return index * rowStep; }
// The x of a header button, counted from the right edge: 0 is exit, 1 is collapse.
inline int headerButtonX(int inner, int fromRight) { return inner - headerButton - fromRight * headerButtonStep; }

// Tabs in one row. When they do not fit, the row scrolls to keep the selected tab, and part of a neighbor, in view.
struct Tabs { std::vector<Span> items; int offset = 0, limit = 0; };
inline Tabs tabs(const std::vector<int>& textWidths, int x, int available, int selected, int offset = 0, bool category = false) {
    Tabs result; int extra = category ? categoryText + tabPadding : 2 * tabPadding, space = category ? categoryGap : tabGap, at = 0;
    for (int text : textWidths) { result.items.push_back({at, text + extra}); at += text + extra + space; }
    available = std::max(0, available);
    result.limit = result.items.empty() ? 0 : std::max(0, at - space - available);
    if (selected >= 0 && selected < static_cast<int>(result.items.size())) {
        const int peek = 24; auto chosen = result.items[selected];
        offset = std::max(offset, chosen.right() + peek - available); // the left edge wins when both cannot show
        offset = std::min(offset, chosen.x - peek);
    }
    result.offset = std::max(0, std::min(offset, result.limit));
    for (auto& item : result.items) item.x += x - result.offset;
    return result;
}

// Content that does not fit goes on further pages of the same height.
inline int pages(int count, int perPage) { return count <= 0 ? 1 : (count + std::max(1, perPage) - 1) / std::max(1, perPage); }
inline int clampPage(int page, int count, int perPage) { return std::max(0, std::min(page, pages(count, perPage) - 1)); }
// The thumb inside a track of `length`: its size shows the share in view, and never gets too small to see.
inline Span thumb(int length, int total, int page, int position) {
    if (total <= page || page <= 0) return {0, length};
    int size = std::min(length, std::max(16, static_cast<int>(static_cast<long long>(length) * page / total)));
    position = std::max(0, std::min(position, total - page));
    return {static_cast<int>(static_cast<long long>(length - size) * position / (total - page)), size};
}
} } }
