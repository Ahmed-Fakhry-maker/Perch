// The dock's choices: which windows count, how programs are grouped and kept, when it steps aside,
// and how the taskbar guard is started. Stand-in windows only; the real taskbar is never touched.
#include "../src/domain/dock_model.h"
#include "../src/platform/taskbar.h"
#include "../src/platform/window_list.h"
#include <iostream>

using namespace dayapp;
namespace {
int checks = 0;
void expect(bool ok, const char* message) { ++checks; if (!ok) throw std::runtime_error(message); }
WindowFacts window(std::uintptr_t id, const wchar_t* title, const wchar_t* path) {
    WindowFacts w; w.id = id; w.title = title; w.path = path; w.visible = true; return w;
}
std::wstring none(const std::wstring&) { return L""; }
void rules() {
    auto w = window(1, L"Plan", L"C:\\Apps\\notes.exe");
    expect(onDock(w), "A visible, titled program window is on the dock");
    auto hidden = w; hidden.visible = false;
    auto cloaked = w; cloaked.cloaked = true;
    auto untitled = w; untitled.title.clear();
    auto tool = w; tool.toolWindow = true;
    auto owned = w; owned.owned = true;
    auto own = w; own.ownProcess = true;
    expect(!onDock(hidden) && !onDock(cloaked) && !onDock(untitled) && !onDock(tool) && !onDock(owned) && !onDock(own), "Hidden, cloaked, untitled, tool, owned and Perch's own windows are not");
    auto asks = tool; asks.appWindow = true;
    auto ownedAsks = owned; ownedAsks.appWindow = true;
    expect(onDock(asks) && onDock(ownedAsks), "unless the window asks to be on the taskbar");
    expect(programName(L"C:\\Windows\\notepad.exe") == L"Notepad" && programName(L"D:/tools/my.app.exe") == L"My.app" && programName(L"x") == L"X", "Names from files");
    expect(dockKey(L"C:/Apps/Notes.EXE") == dockKey(L"c:\\apps\\notes.exe"), "One program, however its path is written");
}
void grouping() {
    DockModel dock;
    std::vector<WindowFacts> open = {window(1, L"A", L"C:\\notes.exe"), window(2, L"B", L"C:\\web.exe"), window(3, L"C", L"C:\\NOTES.exe")};
    dock.update(open, none);
    expect(dock.items().size() == 2 && dock.items()[0].name == L"Notes" && dock.items()[0].windows.size() == 2 && dock.items()[1].windows.size() == 1, "Windows of one program share its place");
    dock.pin(L"C:\\mail.exe"); dock.pin(L"C:\\WEB.exe"); dock.pin(L"c:/mail.exe");
    expect(dock.pinned().size() == 2, "A program is kept once");
    dock.update(open, [](const std::wstring& path) { return path == L"C:\\mail.exe" ? std::wstring(L"Mail") : std::wstring(); });
    expect(dock.items().size() == 3 && dock.items()[0].name == L"Mail" && !dock.items()[0].running() && dock.items()[1].key == dockKey(L"C:\\web.exe") && dock.items()[1].running(),
           "Kept programs come first, in the order kept, running or not");
    expect(dock.items()[2].name == L"Notes" && dock.items()[2].pinned == false, "then the others");
    std::vector<WindowFacts> later = {window(4, L"D", L"C:\\paint.exe"), window(2, L"B", L"C:\\web.exe"), window(1, L"A", L"C:\\notes.exe")};
    dock.update(later, none);
    expect(dock.items().size() == 4 && dock.items()[2].name == L"Notes" && dock.items()[3].name == L"Paint", "Open programs keep their places as windows change order");
    dock.unpin(L"c:\\MAIL.EXE");
    dock.update(later, none);
    expect(dock.items().size() == 3 && dock.items()[0].key == dockKey(L"c:\\web.exe"), "A program no longer kept leaves when it is not open");
    DockModel again; again.load(dock.saved());
    expect(again.pinned() == dock.pinned() && again.saved() == L"C:\\WEB.exe", "Kept programs are saved and read back");
    again.load(L"||C:\\a.exe||C:\\A.EXE|C:\\b.exe|");
    expect(again.pinned().size() == 2, "Empty and repeated entries are skipped");
    std::vector<WindowFacts> many;
    for (int i = 0; i < 30; ++i) many.push_back(window(100 + i, L"W", (L"C:\\app" + std::to_wstring(i) + L".exe").c_str()));
    DockModel full; full.update(many, none);
    expect(full.items().size() == DockModel::most, "At most sixteen programs");
}
void stepping() {
    Box screen{0, 0, 1920, 1080};
    expect(fullScreen(Box{0, 0, 1920, 1080}, screen, false) && !fullScreen(Box{-8, -8, 1928, 1088}, screen, true) && !fullScreen(Box{0, 0, 1920, 1040}, screen, false),
           "A game or video fills the screen; a maximized window over a hidden taskbar does not count as full screen");
    expect(onBottomEdge(5, 1079, screen) && onBottomEdge(1919, 1078, screen) && !onBottomEdge(5, 1077, screen) && !onBottomEdge(1920, 1079, screen), "The bottom edge is its last two rows of pixels");
    expect(calledBack(true, 900, 700, 1220, 60, 0) && calledBack(true, 650, 700, 1220, 60, 0) && !calledBack(true, 100, 700, 1220, 60, 0),
           "Below the dock, the pointer calls it back at once");
    expect(!calledBack(true, 100, 700, 1220, 60, edgeRest - 1) && calledBack(true, 100, 700, 1220, 60, edgeRest) && calledBack(true, 1900, 700, 1220, 60, 900),
           "anywhere else along the bottom edge once it rests there");
    expect(!calledBack(false, 900, 700, 1220, 60, 5000), "and never away from the edge");
    Box dock{700, 1000, 1220, 1060};
    expect(overlaps(Box{0, 0, 1920, 1040}, dock) && !overlaps(Box{0, 0, 1920, 1000}, dock) && !overlaps(Box{0, 0, 600, 1080}, dock), "A window steps on the dock only where they meet");
    expect(covers(Box{0, 0, 1920, 1080}, Box{0, 0, 1920, 1080}) && covers(Box{-8, -8, 1928, 1088}, Box{0, 0, 1920, 1080}) && !covers(Box{0, 0, 1920, 1040}, Box{0, 0, 1920, 1080}), "Full screen");
}
void guard() {
    unsigned long process = 0; int state = -1;
    expect(taskbarGuardArguments(L"\"C:\\Perch\\Perch.exe\" --taskbar-guard 4242 3", process, state) && process == 4242 && state == 3, "The guard knows whom to wait for and what to put back");
    expect(!taskbarGuardArguments(L"Perch.exe --taskbar-guard", process, state) && !taskbarGuardArguments(L"Perch.exe --taskbar-guard 0 3", process, state) &&
           !taskbarGuardArguments(L"Perch.exe --taskbar-guard 12 -1", process, state) && !taskbarGuardArguments(L"Perch.exe --taskbar-guard 12 3 more", process, state) &&
           !taskbarGuardArguments(L"Perch.exe --background", process, state), "and refuses anything else");
    auto taskbar = makeTaskbarControl(false);
    expect(taskbar->state() >= 0 && !taskbar->hidden() && taskbar->hide(taskbar->state()) && taskbar->hidden(), "The stand-in taskbar hides");
    expect(taskbar->restore(2) && !taskbar->hidden(), "and comes back");
}
void standIn() {
    auto list = makeWindowList(false);
    expect(!list->real(), "Tests use made-up windows");
    DockModel dock; dock.update(list->windows(), [&](const std::wstring& path) { return list->name(path); });
    expect(dock.items().size() == 2 && dock.items()[0].name == L"Stand-in notes" && dock.items()[1].windows.size() == 2, "Two made-up programs, without their helper and dialog windows");
    list->activate(3);
    expect(list->foreground() == 3, "Switching");
    list->minimize(3);
    expect(list->foreground() == 0, "Minimizing");
    list->close(3);
    dock.update(list->windows(), [&](const std::wstring& path) { return list->name(path); });
    expect(dock.items()[1].windows.size() == 1, "Closing");
    expect(list->launch(L"C:\\Stand-in\\notes.exe") && list->windows().size() == 5, "Opening another window");
}
void reordering() {
    DockModel dock;
    dock.pin(L"C:\\a.exe"); dock.pin(L"C:\\b.exe"); dock.pin(L"C:\\c.exe");
    std::vector<WindowFacts> open = {window(1, L"W", L"C:\\web.exe"), window(2, L"B", L"C:\\b.exe")};
    dock.update(open, none);
    expect(dock.move(0, 2) && dock.saved() == L"C:\\b.exe|C:\\c.exe|C:\\a.exe", "A kept program dragged right lands there, the others closing up");
    expect(dock.items().size() == 4 && dock.items()[0].name == L"B" && dock.items()[0].running() && dock.items()[2].name == L"A" && dock.items()[3].name == L"Web",
           "The dock shows the new order at once, open windows and all");
    expect(dock.move(2, 0) && dock.saved() == L"C:\\a.exe|C:\\b.exe|C:\\c.exe", "and dragged back left");
    expect(!dock.move(1, 1) && !dock.move(0, 3) && !dock.move(3, 0) && dock.saved() == L"C:\\a.exe|C:\\b.exe|C:\\c.exe",
           "A drop on its own place, or outside the kept programs, changes nothing");
    dock.move(1, 2);
    dock.update(open, none);
    expect(dock.items()[1].name == L"C" && dock.items()[2].name == L"B" && dock.items()[3].name == L"Web", "Reading the windows again keeps the order");
    DockModel again; again.load(dock.saved());
    expect(again.pinned() == dock.pinned(), "The order is saved and read back");
    DockModel unseen; unseen.pin(L"C:\\x.exe"); unseen.pin(L"C:\\y.exe");
    expect(unseen.move(1, 0) && unseen.saved() == L"C:\\y.exe|C:\\x.exe" && unseen.items().empty(), "Before the dock first shows, only the kept list moves");
    std::vector<int> order = {0, 1, 2, 3};
    moveWithin(order, 3, 1); expect((order == std::vector<int>{0, 3, 1, 2}), "Moving within a list");
    moveWithin(order, 0, 9); expect((order == std::vector<int>{0, 3, 1, 2}), "but not beyond it");
    std::vector<long> middles = {30, 80, 130};
    expect(dropPlace(middles, -50) == 0 && dropPlace(middles, 54) == 0 && dropPlace(middles, 56) == 1 && dropPlace(middles, 129) == 2 && dropPlace(middles, 900) == 2,
           "A drag lands in the kept place nearest the pointer, never past the last");
    expect(dropPlace(std::vector<long>{40}, 400) == 0, "With one kept program it stays where it is");
}
void turning() {
    std::vector<std::uintptr_t> windows{30, 10, 20}; // front to back
    expect(nextWindow(windows, 99, 1) == 30 && nextWindow(windows, 99, -1) == 30, "Turning the wheel over a program in the background brings its front window");
    expect(nextWindow(windows, 10, 1) == 20 && nextWindow({20, 30, 10}, 20, 1) == 30 && nextWindow({30, 20, 10}, 30, 1) == 10, "then each turn the next window, whatever came to the front");
    expect(nextWindow(windows, 10, -1) == 30 && nextWindow(windows, 30, -1) == 20, "and turning back returns");
    expect(nextWindow({}, 10, 1) == 0 && nextWindow({7}, 7, 1) == 7, "A program with one window keeps it, and one without has none");
}
void looks() {
    auto solid = dockLook(false, false);
    expect(!solid.glass && !solid.blur && solid.fill == 240, "The usual bar is nearly solid, without glass");
    auto glass = dockLook(true, false);
    expect(glass.glass && glass.blur && glass.fill == glassShade && glassShade >= 160 && glassShade <= 200, "Glass lets the blurred screen show through, under a neutral shade dark enough for text");
    auto contrast = dockLook(true, true), contrastSolid = dockLook(false, true);
    expect(!contrast.glass && !contrast.blur && contrast.fill == 255 && contrastSolid.fill == 255, "High contrast is always solid");
}
}
int main() {
    try {
        rules(); grouping(); reordering(); turning(); looks(); stepping(); guard(); standIn();
        std::cout << "PASS: " << checks << " dock checks (window rules, kept programs and their order, the wheel over a program, solid and glass looks, stepping aside and coming back, taskbar guard; stand-in windows and taskbar only).\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL after " << checks << ": " << error.what() << "\n";
        return 1;
    }
}
