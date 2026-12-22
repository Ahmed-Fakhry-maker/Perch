// Clipboard history, download notices and their stand-ins. Nothing here reads the real clipboard
// or watches the real Downloads folder.
#include "../src/domain/clip_history.h"
#include "../src/platform/clipboard_access.h"
#include "../src/platform/folder_watch.h"
#include <fstream>
#include <iostream>

using namespace dayapp;
namespace {
int checks = 0;
void expect(bool ok, const char* message) { ++checks; if (!ok) throw std::runtime_error(message); }
void history() {
    ClipHistory h;
    expect(!h.add(L"", 1) && !h.add(L" \r\n\t", 1) && !h.add(std::wstring(ClipHistory::longest + 1, L'x'), 1), "Empty, blank and very long text is not kept");
    expect(h.add(L"first", 1) && h.add(L"second", 2) && h.add(L"first", 3), "Text is kept");
    expect(h.items().size() == 2 && h.items()[0].text == L"first" && h.items()[0].at == 3, "Copying the same text again brings it to the top");
    h.pin(1, true);
    for (int i = 0; i < 40; ++i) h.add(L"copy " + std::to_wstring(i), 10 + i);
    std::size_t pinned = 0;
    for (const auto& c : h.items()) if (c.pinned) ++pinned;
    expect(h.items().size() == ClipHistory::limit + 1 && pinned == 1, "Thirty are kept, besides pinned text");
    expect(h.items().back().text == L"second" && h.items().back().pinned, "Pinned text stays when old copies go");
    expect(h.items()[0].text == L"copy 39", "Newest first");
    h.add(L"second", 99);
    expect(h.items()[0].text == L"second" && h.items()[0].pinned, "and keeps its pin when copied again");
    h.add(h.items()[1].text, 100); // the entry itself, as clicking it does
    expect(h.items()[0].text == L"copy 39" && h.items()[1].text == L"second" && h.items().size() == ClipHistory::limit + 1, "An entry copied from the list moves up whole");
    expect(h.matching(L"COPY 3").size() == 12 && h.matching(L"").size() == h.items().size(), "Searching ignores case, matches each word anywhere (copy 13, 23 and 30 to 39); nothing typed matches all");
    expect(h.matching(L"copy 39").size() == 1 && h.matching(L"seco nd").size() == 1 && h.matching(L"missing").empty(), "Every word must match");
    h.clear();
    expect(h.items().size() == 1 && h.items()[0].text == L"second", "Clearing keeps pinned text");
    h.remove(0);
    expect(h.items().empty(), "Removing");
    h.add(L"x", 1); h.pin(0, true); h.forget();
    expect(h.items().empty(), "Forgetting takes pinned text too");
}
void words() {
    expect(clipPreview(L"  one\r\n\r\n two\tthree  ") == L"one two three", "A preview is one line");
    auto cut = clipPreview(std::wstring(200, L'a'), 10);
    expect(cut.size() == 10 && cut.back() == L'\u2026', "and is cut with an ellipsis");
    expect(clipAge(0, 30000) == L"Just now" && clipAge(0, 5 * 60000) == L"5 min ago" && clipAge(0, 125 * 60000) == L"2 h ago", "Ages");
}
void standIn() {
    auto clipboard = makeClipboardAccess(false);
    bool skipped = true;
    expect(clipboard->text(nullptr, skipped) == L"Stand-in copy one" && !skipped, "The stand-in's first copy");
    clipboard->text(nullptr, skipped);
    expect(clipboard->text(nullptr, skipped).empty() && skipped, "and a private one, which is skipped");
    expect(clipboard->setText(nullptr, L"anything") && clipboard->listen(nullptr, true), "It accepts everything and changes nothing");
}
std::wstring folder() {
    wchar_t temp[MAX_PATH]{}; GetTempPathW(MAX_PATH, temp);
    std::wstring path = std::wstring(temp) + L"Perch.FolderWatch." + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(path.c_str(), nullptr);
    return path;
}
void write(const std::wstring& path, const char* text) { std::ofstream(path.c_str(), std::ios::binary) << text; }
void watch() {
    expect(FolderWatch::partial(L"Report.PDF.crdownload") && FolderWatch::partial(L"movie.mkv.part") && FolderWatch::partial(L"~$draft.docx"), "Downloads in progress");
    expect(!FolderWatch::partial(L"report.pdf") && !FolderWatch::partial(L"setup.exe"), "Finished files");
    auto dir = folder();
    write(dir + L"\\old.txt", "already here");
    FolderWatch w;
    expect(w.start(dir, 1000) && w.watching(), "Watching a folder");
    expect(w.poll(1100).empty(), "Files already there are not reported");
    write(dir + L"\\new.pdf.crdownload", "half");
    Sleep(50);
    expect(w.poll(1200).empty(), "A download in progress is not reported");
    MoveFileW((dir + L"\\new.pdf.crdownload").c_str(), (dir + L"\\new.pdf").c_str());
    Sleep(50);
    expect(w.poll(1300).empty(), "A finished name waits until it has settled");
    HANDLE open = CreateFileW((dir + L"\\new.pdf").c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    expect(w.poll(1300 + FolderWatch::settle).empty(), "and while an app still writes it");
    CloseHandle(open);
    auto arrived = w.poll(1400 + FolderWatch::settle);
    expect(arrived.size() == 1 && arrived[0].name == L"new.pdf" && arrived[0].size == 4, "then it is reported once");
    expect(w.poll(9000).empty(), "and only once");
    w.stop();
    for (auto name : {L"\\old.txt", L"\\new.pdf"}) DeleteFileW((dir + name).c_str());
    RemoveDirectoryW(dir.c_str());
}
}
int main() {
    try {
        history();
        words();
        standIn();
        watch();
        std::cout << "PASS: " << checks << " checks (clipboard history, stand-in clipboard, download notices in a temporary folder).\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL after " << checks << ": " << error.what() << "\n";
        return 1;
    }
}
