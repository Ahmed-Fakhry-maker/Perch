#include "lyrics_window.h"

namespace dayapp {
LyricsWindow::LyricsWindow(Options& options, std::function<void(int)> changed, std::function<std::int64_t()> position)
    : Panel(L"Perch.Lyrics", L"Lyrics"), options_(options), changed_(std::move(changed)), position_(std::move(position)) {}

void LyricsWindow::build() {
    title_ = label(L"Lyrics", Font::Title);
    on_ = check(L"Find lyrics for the music that plays", On, options_.on);
    about_ = label(L"", Font::Small);
    song_ = label(L"", Font::Strong);
    lines_ = art(Lines, L"Lyrics");
    plain_ = field(Plain, L"", 30000, ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL);
    inNotch_ = check(L"Show the line being sung in the closed notch", InNotch, options_.inNotch);
    status_ = label(L"", Font::Small);
    useStatus(status_);
}
int LyricsWindow::arrange(int width) {
    int y = 8;
    place(title_, 0, y, width, 32); y += 42;
    place(on_, 0, y, width, 32); y += 36;
    place(about_, 0, y, width, 58); y += 64;
    place(song_, 0, y, width, 28); y += 34;
    laidTimed_ = timed(); laidPlain_ = plain();
    ShowWindow(lines_, laidTimed_ ? SW_SHOWNA : SW_HIDE);
    ShowWindow(plain_, laidPlain_ ? SW_SHOWNA : SW_HIDE);
    if (laidTimed_) { place(lines_, 0, y, width, rows * 30 + 12); y += rows * 30 + 20; }
    else if (laidPlain_) { place(plain_, 0, y, width, 220); y += 228; }
    place(inNotch_, 0, y, width, 32); y += 40;
    place(status_, 0, y, width, 40);
    return y + 44;
}
void LyricsWindow::opened() {
    update(view_);
    if (timed()) SetTimer(window_, Follow, 200, nullptr);
}
void LyricsWindow::update(const View& view) {
    view_ = view;
    if (!window_) return;
    bool layout = timed() != laidTimed_ || plain() != laidPlain_; // turned on or off, or other lyrics came
    setChecked(on_, options_.on); setChecked(inNotch_, options_.inNotch);
    EnableWindow(inNotch_, options_.on);
    setText(about_, options_.on ? L"Lyrics come from LRCLIB, a free collection of lyrics. Perch sends it the title, singer, album and length of the music that plays."
                                : L"Off. When on, Perch sends the title, singer, album and length of the music that plays to LRCLIB to find its lyrics. No account is needed.");
    setText(song_, !options_.on ? L"" : view_.song.empty() ? L"Nothing is playing." : view_.artist.empty() ? view_.song : view_.song + L" \u2014 " + view_.artist);
    std::wstring key = plain() ? view_.song + L"\x1F" + view_.artist + L"\x1F" + std::to_wstring(view_.lyrics.lines.size()) : L"";
    if (key != plainFor_) {
        std::wstring text;
        if (!key.empty()) for (const auto& l : view_.lyrics.lines) text += l.text + L"\r\n";
        setText(plain_, text);
        plainFor_ = key;
    }
    if (layout) relayout();
    current_ = -2;
    follow();
    if (timed() && visible()) SetTimer(window_, Follow, 200, nullptr);
    if (!options_.on) say(L"");
    else if (!view_.error.empty()) say(view_.error, true);
    else if (view_.song.empty()) say(L"Lyrics follow the music the notch shows. Settings can turn that on.");
    else if (view_.fetching) say(L"Looking for the lyrics\u2026");
    else if (view_.missing) say(L"LRCLIB has no lyrics for this song.");
    else if (view_.lyrics.instrumental) say(L"LRCLIB lists this as instrumental.");
    else if (plain()) say(L"These lyrics have no times, so they do not follow the song.");
    else say(L"");
}
void LyricsWindow::follow() {
    if (!timed()) return;
    auto position = position_();
    int line = position < 0 ? -1 : lyricAt(view_.lyrics.lines, position + 150);
    if (line == current_) return;
    current_ = line;
    setText(lines_, line >= 0 ? view_.lyrics.lines[line].text : L""); // for screen readers
    redraw(lines_);
}
void LyricsWindow::timer(UINT_PTR id) {
    if (id != Follow) return;
    if (!visible() || !timed()) { KillTimer(window_, Follow); return; }
    follow();
}
bool LyricsWindow::draw(const DRAWITEMSTRUCT& item) {
    if (item.CtlID != Lines) return false;
    HDC dc = item.hDC; RECT r = item.rcItem;
    ui::fill(dc, r, palette.canvas);
    ui::rounded(dc, r, static_cast<float>(px(10)), palette.surface, palette.line);
    const auto& lines = view_.lyrics.lines;
    int row = px(30), top = r.top + px(6);
    for (int i = 0; i < rows; ++i) {
        int index = current_ + i - rows / 2;
        if (index < 0 || index >= static_cast<int>(lines.size())) continue;
        RECT line{r.left + px(14), top + i * row, r.right - px(14), top + (i + 1) * row};
        bool now = index == current_;
        auto text = lines[index].text.empty() ? std::wstring(L"\u266A") : lines[index].text;
        ui::label(dc, text, line, font(now ? Font::Strong : Font::Normal), now ? palette.text : palette.muted, DT_CENTER);
    }
    return true;
}
void LyricsWindow::command(int id, int code) {
    if (code != BN_CLICKED) return;
    if (id == On) options_.on = checked(on_);
    else if (id == InNotch) options_.inNotch = checked(inNotch_);
    else return;
    changed_(id);
}
}
