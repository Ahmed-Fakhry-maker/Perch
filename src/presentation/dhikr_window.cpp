#include "dhikr_window.h"
#include "../platform/text_file.h"
#include <shellapi.h>

namespace dayapp {
namespace {
const int targets[] = {33, 34, 99, 100, 1000, 0};
constexpr int targetCount = 6;
const wchar_t* targetNames[] = {L"33", L"34", L"99", L"100", L"1,000", L"No target"};
const wchar_t* prayerNames[] = {L"Fajr", L"Dhuhr", L"Asr", L"Maghrib", L"Isha"};
const wchar_t* adhkarTemplate =
    L"# Your adhkar for the Perch tasbih: one a line. End a line with | and a number to count to it.\r\n"
    L"# Lines that start with # are notes. Save this file, then open the tasbih again.\r\n";
constexpr UINT_PTR flashTimer = 1;
const wchar_t* weekdays[] = {L"Sunday", L"Monday", L"Tuesday", L"Wednesday", L"Thursday", L"Friday", L"Saturday"};
std::wstring dayName(int day, int today) {
    auto date = civil::gregorianDate(day);
    std::wstring when = day == today ? L"Today" : day == today - 1 ? L"Yesterday" : weekdays[civil::weekday(day)];
    return when + L", " + civil::number(date.day) + L" " + civil::monthName(date.month);
}
}

DhikrWindow::DhikrWindow(const std::wstring& directory) : Panel(L"Perch.Dhikr", L"Tasbih and prayer log"), directory_(directory) {}
int DhikrWindow::today() {
    SYSTEMTIME now{}; GetLocalTime(&now);
    return civil::gregorianDay({now.wYear, now.wMonth, now.wDay});
}
void DhikrWindow::load() {
    phrases_ = builtInAdhkar();
    try { auto own = parseAdhkar(readTextFile(adhkarFile())); phrases_.insert(phrases_.end(), own.begin(), own.end()); } catch (const std::exception&) {}
    auto settings = directory_ + L"\\settings.ini";
    wchar_t saved[160]{};
    GetPrivateProfileStringW(L"Extras", L"Tasbih", L"", saved, 160, settings.c_str());
    tasbih_ = Tasbih::load(saved, static_cast<int>(phrases_.size()));
    int target = static_cast<int>(GetPrivateProfileIntW(L"Extras", L"TasbihTarget", 33, settings.c_str()));
    target_ = 33;
    for (int t : targets) if (t == target) target_ = t;
    try { log_ = prayer::PrayerLog::load(readTextFile(directory_ + L"\\prayer-log.txt")); } catch (const std::exception&) {}
    day_ = today();
}
const Dhikr& DhikrWindow::dhikr() const {
    int index = tasbih_.current();
    return phrases_[index >= 0 && index < static_cast<int>(phrases_.size()) ? index : 0];
}
int DhikrWindow::chosenTarget() const { return target_; }
std::wstring DhikrWindow::tasbihState() const {
    int goal = tasbih_.goal(target_);
    return goal > 0 ? number(tasbih_.count()) + L" of " + number(goal) : number(tasbih_.count()) + L" counted";
}
std::wstring DhikrWindow::logState() const {
    int prayed = log_.count(today());
    return number(prayed) + L" of 5 today";
}
void DhikrWindow::setPrayed(int day, int index, bool on) {
    auto before = log_;
    log_.set(day, index, on);
    try { saveLog(); } catch (...) { log_ = before; throw; }
    refresh();
}
void DhikrWindow::saveTasbih() const {
    auto settings = directory_ + L"\\settings.ini";
    if (!WritePrivateProfileStringW(L"Extras", L"Tasbih", tasbih_.save().c_str(), settings.c_str()) ||
        !WritePrivateProfileStringW(L"Extras", L"TasbihTarget", number(target_).c_str(), settings.c_str()))
        throw std::runtime_error("Could not save the count. Check that your data folder is writable.");
}
void DhikrWindow::saveLog() const { writeTextFile(directory_ + L"\\prayer-log.txt", log_.save()); }
void DhikrWindow::showLog() { if (window_) SetFocus(prayers_[0]); }

void DhikrWindow::build() {
    label(L"Tasbih", Font::Title);
    std::vector<std::wstring> names{L"After prayer: 33 SubhanAllah, 33 Alhamdulillah, 34 Allahu Akbar"};
    for (const auto& p : phrases_) names.push_back(p.text == p.name ? p.name : p.name + L"   \u00b7   " + p.text);
    phrase_ = choice(Phrase, names, tasbih_.phrase() + 1);
    std::vector<std::wstring> goals(targetNames, targetNames + targetCount);
    target_choice_ = choice(Target, goals, 0);
    counter_ = button(L"", Count);
    undo_ = button(L"Undo", Undo);
    reset_ = button(L"Start again", Reset);
    stats_ = label(L"", Font::Small, SS_RIGHT);
    adhkarNote_ = label(L"Add your own adhkar, of any length, to adhkar.txt in the data folder.", Font::Small);
    adhkar_ = button(L"Open adhkar.txt", Adhkar);
    logTitle_ = label(L"Prayer log", Font::Title);
    earlier_ = button(L"Previous day", Earlier);
    dayLabel_ = label(L"", Font::Strong, SS_CENTER | SS_CENTERIMAGE);
    later_ = button(L"Next day", Later);
    for (int i = 0; i < prayer::PrayerLog::prayers; ++i) prayers_[i] = button(prayerNames[i], FirstPrayer + i);
    week_ = art(Week, L"The last seven days");
    streak_ = label(L"", Font::Small);
    refresh();
}
int DhikrWindow::arrange(int width) {
    place(GetWindow(window_, GW_CHILD), 0, 8, width, 32); // the title
    int targetWidth = 130;
    place(phrase_, 0, 50, width - targetWidth - 12, 32); place(target_choice_, width - targetWidth, 50, targetWidth, 32);
    place(counter_, 0, 94, width, 178);
    place(undo_, 0, 284, 100, 38); place(reset_, 110, 284, 124, 38); place(stats_, 244, 284, width - 244, 38);
    int note = ui::wrappedTextHeight(adhkarNote_, dpi_, width - 180, 38);
    place(adhkarNote_, 0, 334, width - 180, note); place(adhkar_, width - 168, 334, 168, 38);
    int y = 334 + std::max(note, 38) + 22;
    place(logTitle_, 0, y, width, 32);
    place(earlier_, 0, y + 42, 44, 38); place(dayLabel_, 52, y + 42, width - 104, 38); place(later_, width - 44, y + 42, 44, 38);
    int gap = 8, chip = (width - gap * 4) / 5;
    for (int i = 0; i < prayer::PrayerLog::prayers; ++i) place(prayers_[i], i * (chip + gap), y + 92, chip, 42);
    place(week_, 0, y + 146, width, 76);
    place(streak_, 0, y + 228, width, 40);
    return y + 268;
}
void DhikrWindow::opened() {
    int now = today();
    if (day_ > now || day_ < now - 30) day_ = now;
    refresh();
}
void DhikrWindow::refresh() {
    if (!window_) return;
    bool sequence = tasbih_.phrase() == Tasbih::afterPrayer;
    if (sequence) {
        SendMessageW(target_choice_, CB_RESETCONTENT, 0, 0);
        SendMessageW(target_choice_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"33 \u00b7 33 \u00b7 34"));
        SendMessageW(target_choice_, CB_SETCURSEL, 0, 0);
    } else if (SendMessageW(target_choice_, CB_GETCOUNT, 0, 0) != targetCount) {
        SendMessageW(target_choice_, CB_RESETCONTENT, 0, 0);
        for (auto name : targetNames) SendMessageW(target_choice_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name));
    }
    if (!sequence) for (int i = 0; i < targetCount; ++i) if (targets[i] == target_) SendMessageW(target_choice_, CB_SETCURSEL, i, 0);
    EnableWindow(target_choice_, !sequence);
    int goal = tasbih_.goal(target_);
    setText(counter_, L"Count " + dhikr().name + L", " + number(tasbih_.count()) + (goal ? L" of " + number(goal) : L"") +
        (tasbih_.reached(target_) ? L", done" : L""));
    redraw(counter_);
    int total = tasbih_.total(today());
    std::wstring stats = L"Today " + number(total);
    if (tasbih_.rounds()) stats += L"   \u00b7   " + number(tasbih_.rounds()) + (tasbih_.rounds() == 1 ? L" round" : L" rounds");
    setText(stats_, stats);
    int now = today();
    setText(dayLabel_, dayName(day_, now));
    EnableWindow(later_, day_ < now);
    EnableWindow(earlier_, day_ > now - 30);
    for (int i = 0; i < prayer::PrayerLog::prayers; ++i) {
        bool on = log_.prayed(day_, i);
        setText(prayers_[i], std::wstring(prayerNames[i]) + (on ? L", prayed" : L""));
        redraw(prayers_[i]);
    }
    int streak = log_.streak(now);
    setText(streak_, streak ? number(streak) + (streak == 1 ? L" day" : L" days") + L" in a row with all five prayers." :
        L"Mark each prayer once you have prayed it. Days with all five build a streak.");
    redraw(week_);
}
void DhikrWindow::press() {
    auto event = tasbih_.press(today(), target_);
    if (event != Tasbih::Event::Counted) {
        flash_ = true; SetTimer(window_, flashTimer, 900, nullptr);
        MessageBeep(MB_OK);
    }
    saveTasbih();
    refresh();
}
void DhikrWindow::command(int id, int code) {
    if (id == Phrase && code == CBN_SELCHANGE) {
        int index = selected(phrase_) - 1;
        tasbih_.choose(index);
        if (index >= 0 && index < static_cast<int>(phrases_.size())) target_ = phrases_[index].target;
        saveTasbih(); refresh(); return;
    }
    if (id == Target && code == CBN_SELCHANGE) {
        int index = selected(target_choice_);
        if (tasbih_.phrase() != Tasbih::afterPrayer && index >= 0 && index < targetCount) { target_ = targets[index]; saveTasbih(); refresh(); }
        return;
    }
    if (id == Week && code == STN_CLICKED) { pickWeekDay(); return; }
    if (code != BN_CLICKED) return;
    switch (id) {
    case Count: press(); break;
    case Undo: tasbih_.undo(today(), target_); saveTasbih(); refresh(); SetFocus(counter_); break;
    case Reset: tasbih_.reset(); saveTasbih(); refresh(); SetFocus(counter_); break;
    case Adhkar: openAdhkarFile(); break;
    case Earlier: if (day_ > today() - 30) { --day_; refresh(); } break;
    case Later: if (day_ < today()) { ++day_; refresh(); } break;
    default:
        if (id >= FirstPrayer && id < FirstPrayer + prayer::PrayerLog::prayers) setPrayed(day_, id - FirstPrayer, !log_.prayed(day_, id - FirstPrayer));
    }
}
void DhikrWindow::timer(UINT_PTR id) {
    if (id != flashTimer) return;
    KillTimer(window_, flashTimer); flash_ = false; redraw(counter_);
}
bool DhikrWindow::key(const MSG& message) {
    if (message.wParam == VK_BACK && GetFocus() != phrase_ && GetFocus() != target_choice_) { command(Undo, BN_CLICKED); return true; }
    if (message.wParam == VK_ADD && GetFocus() == counter_) { press(); return true; }
    return false;
}
void DhikrWindow::openAdhkarFile() {
    auto file = adhkarFile();
    if (GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES) writeTextFile(file, adhkarTemplate);
    // Notepad, not the file's association: the file must open as text.
    auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", L"notepad.exe", (L"\"" + file + L"\"").c_str(), nullptr, SW_SHOWNORMAL));
    if (result <= 32) throw std::runtime_error("Could not open adhkar.txt. Find it in the data folder.");
    say(L"After saving adhkar.txt, close and open the tasbih again to see your adhkar.");
}
void DhikrWindow::pickWeekDay() {
    POINT at{}; GetCursorPos(&at); ScreenToClient(week_, &at);
    RECT r{}; GetClientRect(week_, &r);
    if (r.right <= 0) return;
    int column = std::max(0, std::min(6, static_cast<int>(at.x * 7 / r.right)));
    day_ = today() - 6 + column; refresh();
}
bool DhikrWindow::draw(const DRAWITEMSTRUCT& item) {
    int id = static_cast<int>(item.CtlID);
    if (id == Count) { drawCounter(item); return true; }
    if (id == Week) { drawWeek(item); return true; }
    if (id >= FirstPrayer && id < FirstPrayer + prayer::PrayerLog::prayers) {
        // The window text says "prayed" for screen readers; the check mark shows it.
        drawButton(item, false, log_.prayed(day_, id - FirstPrayer), prayerNames[id - FirstPrayer]);
        return true;
    }
    if (id == Earlier || id == Later) {
        drawButton(item, false, false, L"");
        chevron(item.hDC, item.rcItem, id == Later, (item.itemState & ODS_DISABLED) ? palette.muted : palette.text);
        return true;
    }
    return false;
}
void DhikrWindow::drawCounter(const DRAWITEMSTRUCT& item) {
    HDC dc = item.hDC; RECT r = item.rcItem;
    bool done = tasbih_.reached(target_), focused = (item.itemState & ODS_FOCUS) != 0, pressed = (item.itemState & ODS_SELECTED) != 0;
    ui::fill(dc, r, palette.canvas);
    COLORREF back = pressed ? palette.selected : flash_ || done ? palette.selected : palette.surface;
    ui::rounded(dc, r, static_cast<float>(px(14)), back, done || flash_ ? palette.accent : palette.line);
    if (focused && !(SendMessageW(item.hwndItem, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS)) {
        RECT f = r; InflateRect(&f, -px(3), -px(3)); ui::outlined(dc, f, static_cast<float>(px(11)), palette.accent, static_cast<float>(std::max(2, px(2))));
    }
    const auto& now = dhikr();
    RECT phrase{r.left + px(16), r.top + px(14), r.right - px(16), r.top + px(54)};
    ui::label(dc, now.text, phrase, font(Font::Title), palette.text, DT_CENTER | (ui::startsRightToLeft(now.text) ? DT_RTLREADING : 0));
    RECT name{r.left + px(16), r.top + px(52), r.right - px(16), r.top + px(74)};
    if (now.name != now.text) ui::label(dc, now.name, name, font(Font::Small), palette.muted, DT_CENTER);
    int goal = tasbih_.goal(target_);
    std::wstring count = number(tasbih_.count()), of = goal ? L" / " + number(goal) : L"";
    SIZE big{}, tail{};
    auto old = SelectObject(dc, font(Font::Huge)); GetTextExtentPoint32W(dc, count.c_str(), static_cast<int>(count.size()), &big);
    SelectObject(dc, font(Font::Normal)); GetTextExtentPoint32W(dc, of.c_str(), static_cast<int>(of.size()), &tail); SelectObject(dc, old);
    int left = (r.left + r.right - big.cx - tail.cx) / 2;
    RECT digits{left, r.top + px(74), left + big.cx + px(2), r.top + px(136)};
    ui::label(dc, count, digits, font(Font::Huge), done ? palette.accent : palette.text);
    RECT rest{digits.right, r.top + px(96), digits.right + tail.cx + px(4), r.top + px(130)};
    ui::label(dc, of, rest, font(Font::Normal), palette.muted);
    std::wstring hint = done ? (tasbih_.phrase() == Tasbih::afterPrayer ? L"Complete. Press again to start over." : L"Target reached. Press again for another round.") :
        tasbih_.phrase() == Tasbih::afterPrayer ? L"Phrase " + number(tasbih_.step() + 1) + L" of 3   \u00b7   Click, Space or Enter" : L"Click, Space or Enter to count";
    RECT bottom{r.left + px(16), r.top + px(136), r.right - px(16), r.top + px(158)};
    ui::label(dc, hint, bottom, font(Font::Small), palette.muted, DT_CENTER);
    if (goal > 0) {
        RECT track{r.left + px(24), r.bottom - px(12), r.right - px(24), r.bottom - px(8)};
        ui::fill(dc, track, palette.line);
        double share = std::min(1.0, tasbih_.count() / static_cast<double>(goal));
        RECT lit = track; lit.right = track.left + static_cast<LONG>((track.right - track.left) * share);
        if (lit.right > lit.left) ui::fill(dc, lit, palette.accent);
    }
}
void DhikrWindow::drawWeek(const DRAWITEMSTRUCT& item) {
    HDC dc = item.hDC; RECT r = item.rcItem; ui::fill(dc, r, palette.canvas);
    int now = today(), width = r.right - r.left;
    static const wchar_t* initials[] = {L"Sun", L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat"};
    for (int i = 0; i < 7; ++i) {
        int day = now - 6 + i;
        RECT column{r.left + width * i / 7 + px(3), r.top, r.left + width * (i + 1) / 7 - px(3), r.bottom};
        bool shown = day == day_, full = log_.count(day) == prayer::PrayerLog::prayers;
        ui::rounded(dc, column, static_cast<float>(px(9)), shown ? palette.selected : palette.surface, shown ? palette.accent : palette.line);
        RECT name{column.left, column.top + px(6), column.right, column.top + px(26)};
        ui::label(dc, day == now ? L"Today" : initials[civil::weekday(day)], name, font(Font::Small), full ? palette.text : palette.muted, DT_CENTER);
        int dot = std::max(4, px(7)), gap = std::max(2, px(3)), total = dot * 5 + gap * 4, x = (column.left + column.right - total) / 2, y = column.top + px(40);
        for (int p = 0; p < prayer::PrayerLog::prayers; ++p) {
            RECT d{x + p * (dot + gap), y, x + p * (dot + gap) + dot, y + dot};
            ui::rounded(dc, d, dot / 2.f, log_.prayed(day, p) ? palette.accent : palette.canvas, log_.prayed(day, p) ? palette.accent : palette.line);
        }
    }
}
}
