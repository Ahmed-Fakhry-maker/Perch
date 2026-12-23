#include "stopwatch_window.h"
#include "message_dialog.h"
#include <commdlg.h>
#include <cstring>

namespace dayapp {
using ui::Canvas; using ui::Icon; using ui::Type;
using Look = ui::Parts::Look;
namespace {
// Minutes and seconds until an hour has passed.
std::wstring lapText(std::uint64_t milliseconds) { auto text = stopwatchTime(milliseconds); return milliseconds < 3600000 ? text.substr(3) : text; }
}
StopwatchWindow::StopwatchWindow() : Board(L"Perch.Stopwatch", L"Stopwatch") {}
std::uint64_t StopwatchWindow::elapsed() const { return clock_.elapsed(GetTickCount64()); }
std::pair<int, int> StopwatchWindow::extremes() const {
    int fastest = 0, slowest = 0;
    for (int i = 1; i < count(); ++i) {
        if (clock_.lapTime(i) < clock_.lapTime(fastest)) fastest = i;
        if (clock_.lapTime(i) > clock_.lapTime(slowest)) slowest = i;
    }
    return {fastest, slowest};
}
std::wstring StopwatchWindow::mark(int lap) const {
    if (count() < 2) return {};
    auto best = extremes();
    return lap == best.first ? L"Best" : lap == best.second ? L"Slowest" : L"";
}
void StopwatchWindow::make() {
    start_ = parts.action(Toggle, L"Start", Look::Primary, true); lap_ = parts.action(Lap, L"Lap", Look::Primary, true);
    pause_ = parts.action(Pause, L"Pause", Look::Secondary, true); reset_ = parts.action(Reset, L"Reset", Look::Secondary, true);
    copy_ = parts.action(Copy, L"Copy results", Look::Secondary); export_ = parts.action(Export, L"Export CSV", Look::Secondary);
    const std::pair<HWND, const wchar_t*> tips[] = {{start_, L"Space"}, {pause_, L"Space"}, {lap_, L"L"}, {reset_, L"R"}, {copy_, L"Ctrl+C"}, {export_, L"Ctrl+E"}};
    for (auto& tip : tips) parts.tip(tip.first, tip.second);
    card_ = parts.picture(L"", [this](Canvas& c) {
        auto now = GetTickCount64(); double right = c.width * 188 / 356.;
        c.card(); c.text(stopwatchTime(clock_.elapsed(now)), 16, 18, right, Type::Huge, c.text());
        auto lap = clock_.running() ? L"Running, lap " + number(count() + 1) : elapsed() ? L"Paused" : std::wstring(L"Ready");
        c.text(lap, 16, 60, right, Type::Small, clock_.running() ? c.accent() : c.muted());
    });
    laps_ = parts.picture(L"No laps yet", [this](Canvas& c) {
        c.card();
        if (!count()) {
            c.text(L"No laps yet", 14, 20, c.width - 14, Type::Body, c.text());
            c.text(L"Press L or choose Lap while it runs.", 14, 46, c.width - 10, Type::Small, c.muted()); return;
        }
        bool averaged = count() < 2;
        for (int i = 0; i < shownLaps && top_ + i < count(); ++i) {
            int lap = count() - 1 - top_ - i; double y = 11 + 27 * i; auto note = mark(lap); bool best = note == L"Best";
            if (note.empty() && !averaged) { note = L"Average " + lapText(clock_.splits().back() / count()).substr(0, 5); averaged = true; }
            c.text(L"Lap " + number(lap + 1), 14, y, count() > 99 ? 68 : 60, Type::Small, c.muted());
            c.text(lapText(clock_.lapTime(lap)), count() > 99 ? 72 : 62, y, c.width - 14, Type::Small, c.text());
            c.text(note, 130, y, c.width - 14, Type::Small, best ? c.accent() : c.muted(), Canvas::Side::Right);
        }
    });
}
void StopwatchWindow::compose(int from) {
    top_ = from; bool running = clock_.running(), used = elapsed() > 0 || count();
    put(card_, 0, 0, 356, 96);
    if (running) { put(lap_, 196, 8, 148, 36); put(pause_, 196, 52, 70, 36); put(reset_, 274, 52, 70, 36); }
    else if (used) { put(start_, 196, 8, 148, 36); put(reset_, 196, 52, 148, 36); }
    else put(start_, 196, 30, 148, 36);
    put(laps_, 364, 0, 236, 96); put(copy_, 608, 0, 112, 44); put(export_, 608, 52, 112, 44);
    std::wstring name = count() ? L"" : L"No laps yet";
    for (int i = 0; i < shownLaps && from + i < count(); ++i) {
        int lap = count() - 1 - from - i; auto note = mark(lap);
        name += (i ? L". Lap " : L"Lap ") + number(lap + 1) + L", " + lapText(clock_.lapTime(lap)) + (note.empty() ? L"" : L", " + note);
    }
    parts.title(laps_, name); parts.redraw(laps_);
}
void StopwatchWindow::update() {
    if (!window_) return;
    bool running = clock_.running(), used = elapsed() > 0 || count();
    parts.title(start_, used ? L"Resume" : L"Start");
    auto enable = [](HWND c, bool on) { if ((IsWindowEnabled(c) != FALSE) != on) EnableWindow(c, on); };
    enable(lap_, clock_.splits().size() < Stopwatch::maxLaps); enable(copy_, used); enable(export_, used);
    parts.title(card_, running ? L"Running, lap " + number(count() + 1) : used ? L"Paused at " + stopwatchTime(elapsed()) : std::wstring(L"Ready")); parts.redraw(card_);
}
std::wstring StopwatchWindow::report(wchar_t separator) const {
    std::wstring sep(1,separator);
    std::wstring output=L"Stopwatch"+sep+(clock_.running()?L"Running":L"Paused")+L"\r\nElapsed"+sep+stopwatchTime(clock_.elapsed(GetTickCount64()))+
        L"\r\nLap"+sep+L"Lap time"+sep+L"Split / total\r\n";
    for(std::size_t i=0;i<clock_.splits().size();++i)
        output+=number(i+1)+sep+stopwatchTime(clock_.lapTime(i))+sep+stopwatchTime(clock_.splits()[i])+L"\r\n";
    if(!clock_.splits().empty()) {
        auto best=extremes();
        output+=L"Best lap"+sep+number(best.first+1)+sep+stopwatchTime(clock_.lapTime(best.first))+L"\r\n";
        output+=L"Slowest lap"+sep+number(best.second+1)+sep+stopwatchTime(clock_.lapTime(best.second))+L"\r\n";
        output+=L"Average lap"+sep+stopwatchTime(clock_.splits().back()/clock_.splits().size())+L"\r\n";
    }
    return output;
}
void StopwatchWindow::copyResults() {
    std::wstring text=report(L'\t');
    HGLOBAL memory=GlobalAlloc(GMEM_MOVEABLE,(text.size()+1)*sizeof(wchar_t));
    if(!memory) throw std::runtime_error("Could not allocate clipboard text.");
    void* data=GlobalLock(memory);
    if(!data){GlobalFree(memory);throw std::runtime_error("Could not prepare clipboard text.");}
    std::memcpy(data,text.c_str(),(text.size()+1)*sizeof(wchar_t));GlobalUnlock(memory);
    if(!OpenClipboard(window_)){GlobalFree(memory);throw std::runtime_error("Clipboard is busy. Try Copy again.");}
    bool ok=EmptyClipboard()&&SetClipboardData(CF_UNICODETEXT,memory);
    CloseClipboard();
    if(!ok){GlobalFree(memory);throw std::runtime_error("Could not copy results.");}
    say(L"Results copied.");
}
void StopwatchWindow::exportResults() {
    // Snapshot before the modal dialog; timing continues while choosing a file.
    std::wstring text=report(L','); wchar_t filename[32768]=L"Perch-stopwatch.csv";
    OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=GetAncestor(window_,GA_ROOT);
    dialog.lpstrFilter=L"CSV files (*.csv)\0*.csv\0All files\0*.*\0";dialog.lpstrFile=filename;
    dialog.nMaxFile=32768;dialog.lpstrDefExt=L"csv";
    dialog.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
    if(!GetSaveFileNameW(&dialog)) {
        if(CommDlgExtendedError()) throw std::runtime_error("Could not open the CSV save dialog.");
        return;
    }
    int length=WideCharToMultiByte(CP_UTF8,0,text.data(),static_cast<int>(text.size()),nullptr,0,nullptr,nullptr);
    std::string bytes(length,'\0');WideCharToMultiByte(CP_UTF8,0,text.data(),static_cast<int>(text.size()),&bytes[0],length,nullptr,nullptr);
    HANDLE file=CreateFileW(filename,GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE) throw std::runtime_error("Could not save CSV. Choose a writable file.");
    DWORD written=0;bool ok=WriteFile(file,bytes.data(),static_cast<DWORD>(bytes.size()),&written,nullptr)&&written==bytes.size();
    bool closed=CloseHandle(file)!=FALSE;
    if(!ok||!closed)throw std::runtime_error("Could not finish saving CSV. Check the destination drive.");
    say(L"Results saved.");
}
void StopwatchWindow::act(int id) {
    auto now = GetTickCount64(); bool used = elapsed() > 0 || count();
    switch (id) {
    case Toggle: case Pause:
        if (clock_.running()) { clock_.pause(now); KillTimer(window_, 1); }
        else { if (!SetTimer(window_, 1, 30, nullptr)) throw std::runtime_error("Could not start the stopwatch."); clock_.start(now); }
        break;
    case Lap:
        if (!clock_.lap(now)) return;
        scrollTo(0); if (clock_.splits().size() == Stopwatch::maxLaps) say(L"1,000 laps is the limit. Copy or export before resetting.");
        break;
    case Reset:
        if (!used || !ui::confirmMessage(window_, L"Reset stopwatch", L"Reset this session?", L"Reset elapsed time and clear every lap? Copy or export first to keep your results.", L"Reset stopwatch")) return;
        clock_.reset(); KillTimer(window_, 1); break;
    case Copy: if (used) copyResults(); return;
    case Export: if (used) exportResults(); return;
    default: return;
    }
    relayout(); update();
}
bool StopwatchWindow::key(const MSG& message) {
    bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0, alt = (GetKeyState(VK_MENU) & 0x8000) != 0; int id = 0;
    if (!alt) switch (message.wParam) {
    case VK_SPACE: id = ctrl ? 0 : Toggle; break; case 'L': id = ctrl ? 0 : Lap; break; case 'R': id = ctrl ? 0 : Reset; break;
    case 'C': id = ctrl ? Copy : 0; break; case 'E': id = ctrl ? Export : 0; break;
    }
    if (!id) return Board::key(message);
    if (!(message.lParam & (1L << 30))) SendMessageW(window_, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), reinterpret_cast<LPARAM>(start_)); // once for a held key
    return true;
}
}
