// The compact notch's size rules, checked against the numbers in the "Perch compact" design.
#include "../src/presentation/compact_layout.h"
#include <iostream>
#include <stdexcept>
#include <string>

using namespace dayapp::ui;
namespace {
int checks = 0;
void expect(bool ok, const std::string& message) { ++checks; if (!ok) throw std::runtime_error(message); }

void frames() {
    auto full = compact::frame(1536, 864);
    expect(full.width == 760 && full.height == 164 && full.headerY == 8 && full.contentY == 52 && full.inner() == 720, "the usual notch is 760 by 164");
    auto small = compact::frame(1280, 720);
    expect(small.width == 760 && small.height == 144 && small.headerY == 2 && small.contentY == 40, "a 720 px screen gets 144 px");
    expect(compact::frame(1920, 820).height == 164 && compact::frame(1920, 819).height == 144, "the switch is where a fifth of the screen is 164");
    for (int height = 720; height <= 2200; height += 7) expect(compact::frame(1920, height).height * 5 <= height, "never more than a fifth of the screen");
    for (int width = 400; width <= 2000; width += 13) for (int height : {600, 720, 864, 1440}) {
        auto f = compact::frame(width, height);
        expect(f.width + 2 * compact::shoulder + 2 * compact::inset <= std::max(width, 0) || f.width == 2 * compact::inset + compact::headerButton, "the notch and its shoulders stay on the screen");
        expect(f.headerY + compact::headerHeight <= f.contentY && f.contentY + compact::contentHeight <= f.height, "header and content fit without touching");
    }
    expect(compact::frame(828, 864).width == 760 && compact::frame(827, 864).width == 759, "narrower than 828 px, the notch shrinks");
}
void columns() {
    // Six tiles in the design: 113.33 wide, 121.33 apart.
    for (int i = 0; i < 6; ++i) {
        auto c = compact::column(720, 6, i);
        expect(std::abs(c.x - i * 121.3333) <= .5 && std::abs(c.width - 113.3333) < 1, "six tiles match the design");
    }
    for (int total : {720, 719, 600, 431, 320}) for (int count = 1; count <= 8; ++count) {
        int smallest = 10000, largest = 0;
        for (int i = 0; i < count; ++i) {
            auto c = compact::column(total, count, i);
            smallest = std::min(smallest, c.width); largest = std::max(largest, c.width);
            if (i) expect(c.x - compact::column(total, count, i - 1).right() == compact::gap, "gaps are exact");
        }
        expect(compact::column(total, count, 0).x == 0 && compact::column(total, count, count - 1).right() == total, "columns fill the row");
        expect(largest - smallest <= 1, "columns are equal");
    }
    auto wide = compact::column(720, 5, 1, 2);
    expect(wide.x == compact::column(720, 5, 1).x && wide.right() == compact::column(720, 5, 2).right(), "a card can cover two columns");
    expect(compact::row(0) == 0 && compact::row(1) == 52 && compact::row(1) + compact::rowHeight == compact::contentHeight, "two rows of cards fill the content");
    expect(compact::headerButtonX(720, 0) == 684 && compact::headerButtonX(720, 1) == 644 && compact::headerButtonX(720, 3) == 564, "header buttons");
}
void tabRows() {
    // The Settings header: General, Notch, Reminders, Dock, Your data, About, starting at x 122.
    auto settings = compact::tabs({46, 36, 62, 30, 56, 36}, 122, 500, 0);
    const int left[] = {122, 194, 256, 344, 400, 482}, width[] = {70, 60, 86, 54, 80, 60};
    for (int i = 0; i < 6; ++i) expect(settings.items[i].x == left[i] && settings.items[i].width == width[i], "settings tabs match the design");
    expect(settings.limit == 0 && settings.offset == 0, "tabs that fit do not scroll");
    auto categories = compact::tabs({32, 24, 37, 26, 16, 47}, compact::categoryStart, 500, 1, 0, true);
    const int start[] = {38, 120, 194, 281, 357, 423};
    for (int i = 0; i < 6; ++i) expect(categories.items[i].x == start[i], "category tabs match the design");
    // Too narrow: whichever tab is selected must be fully in view, and the ends must not leave empty space.
    for (int room : {120, 200, 300}) for (int chosen = 0; chosen < 6; ++chosen) for (int from : {0, 90, 9999}) {
        auto t = compact::tabs({46, 36, 62, 30, 56, 36}, 100, room, chosen, from);
        expect(t.items[chosen].x >= 100 && t.items[chosen].right() <= 100 + room, "the selected tab is in view");
        expect(t.offset >= 0 && t.offset <= t.limit && t.items.back().right() >= 100 + room, "no empty space after the last tab");
    }
    expect(compact::tabs({}, 0, 100, -1).items.empty(), "no tabs");
}
void paging() {
    expect(compact::pages(0, 3) == 1 && compact::pages(3, 3) == 1 && compact::pages(4, 3) == 2 && compact::pages(5, 0) == 5, "page counts");
    expect(compact::clampPage(5, 4, 3) == 1 && compact::clampPage(-1, 4, 3) == 0, "pages stay in range");
    auto all = compact::thumb(92, 3, 3, 0);
    expect(all.x == 0 && all.width == 92, "a full thumb when everything shows");
    for (int total : {4, 9, 40, 5000}) {
        auto first = compact::thumb(92, total, 3, 0), last = compact::thumb(92, total, 3, total - 3), past = compact::thumb(92, total, 3, total * 2);
        expect(first.x == 0 && last.right() == 92 && past.x == last.x, "the thumb reaches both ends");
        expect(first.width >= 16 && first.width < 92, "the thumb stays visible");
    }
}
}
int main() {
    try { frames(); columns(); tabRows(); paging(); }
    catch (const std::exception& error) { std::cerr << "FAIL after " << checks << ": " << error.what() << '\n'; return 1; }
    std::cout << "PASS: " << checks << " compact layout checks (frame, columns, tabs, pages).\n";
}
