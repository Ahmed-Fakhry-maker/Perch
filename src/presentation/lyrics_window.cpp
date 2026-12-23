#include "lyrics_window.h"

namespace dayapp {
using ui::Canvas; using ui::Icon; using ui::Type;
using Look = ui::Parts::Look;
namespace {
std::wstring minutes(std::int64_t ms) {
    auto s = static_cast<int>(ms / 1000);
    return (s < 600 ? L"0" : L"") + number(s / 60) + (s % 60 < 10 ? L":0" : L":") + number(s % 60);
}
}
LyricsWindow::LyricsWindow(Options& options, std::function<void(int)> changed, std::function<std::int64_t()> position, std::function<std::int64_t()> length)
    : Board(L"Perch.Lyrics", L"Lyrics"), options_(options), changed_(std::move(changed)), position_(std::move(position)), length_(std::move(length)) {}

void LyricsWindow::make() {
    lines_ = parts.picture(L"", [this](Canvas& c) { drawLines(c); });
    song_ = parts.picture(L"", [this](Canvas& c) {
        c.card(false, ui::compact::rowRadius);
        c.text(view_.song.empty() ? L"Nothing is playing" : view_.song, 14, 5, c.width - 8, Type::Small, c.text());
        c.text(view_.song.empty() ? L"Play some music" : played(), 14, 22, c.width - 8, Type::Small, c.muted());
    });
    inNotch_ = parts.toggle(InNotch, Icon::NotchLyrics, L"Show in the notch", options_.inNotch); parts.tip(inNotch_, L"The line being sung, in the closed notch");
    on_ = parts.toggle(On, Icon::Lyrics, L"Find lyrics for the music", options_.on);
    turnOn_ = parts.action(TurnOn, L"Turn on lyrics", Look::Primary);
    intro_ = parts.picture(L"Lyrics for the music that plays. When on, Perch sends the title, singer, album and length of the music to LRCLIB to find its lyrics. No account is needed.", [](Canvas& c) {
        c.card(); c.icon(Icon::Lyrics, 16, 14, 20, c.accent());
        c.text(L"Lyrics for the music that plays", 46, 13, c.width - 14, Type::Body, c.text());
        c.lines(L"When on, Perch sends the title, singer, album and length of the music to LRCLIB to find its lyrics. No account is needed.", 16, 45, c.width - 14, 2, 18, Type::Small, c.muted());
    });
    about_ = parts.picture(L"From LRCLIB, a free collection of lyrics. Perch sends it the title, singer, album and length of the music that plays.", [](Canvas& c) {
        c.card(); c.icon(Icon::Info, 16, 14, 20, c.accent());
        c.text(L"From LRCLIB, a free collection", 46, 13, c.width - 14, Type::Body, c.text());
        c.lines(L"Perch sends it the title, singer, album and length of the music that plays.", 16, 45, c.width - 14, 2, 18, Type::Small, c.muted());
    });
}
ui::Board::Rows LyricsWindow::rows() const {
    if (!options_.on) return {1, 1};
    return {(plain() ? std::max(1, static_cast<int>(view_.lyrics.lines.size()) - plainLines + 1) : 1) + 1, 1}; // the choices come after the last line
}
void LyricsWindow::compose(int from) {
    if (!options_.on) { put(intro_, 0, 0, 552, 96); put(turnOn_, 560, 26, 160, 44); return; }
    if (from == rows().total - 1) { put(on_, 0, 0, 250, 44); put(about_, 258, 0, 462, 96); return; }
    put(lines_, 0, 0, 512, 96); put(song_, 520, 0, 200, 44); put(inNotch_, 520, 52, 200, 44);
}
void LyricsWindow::explain(std::wstring& title, std::wstring& line) const {
    if (!view_.error.empty()) { title = L"No answer yet"; line = view_.error; }
    else if (view_.song.empty()) { title = L"Nothing is playing"; line = L"Lyrics follow the music the notch shows. Settings can turn that on."; }
    else if (view_.fetching) { title = L"Looking for the lyrics\u2026"; line = L"In the LRCLIB collection."; }
    else if (view_.missing) { title = L"No lyrics for this song"; line = L"LRCLIB does not have them."; }
    else if (view_.lyrics.instrumental) { title = L"Instrumental"; line = L"LRCLIB lists this one without words."; }
}
void LyricsWindow::drawLines(Canvas& c) const {
    c.card(); auto middle = Canvas::Side::Center; const auto& all = view_.lyrics.lines; int count = static_cast<int>(all.size());
    auto text = [&](int i) { return i < 0 || i >= count ? std::wstring() : all[i].text.empty() ? std::wstring(L"\u266A") : all[i].text; };
    if (timed()) {
        c.text(text(current_ - 1), 14, 8, c.width - 14, Type::Small, c.muted(), middle);
        auto now = text(current_); bool fits = c.measure(now, Type::Large) <= c.width - 28;
        c.text(now, 14, fits ? 34 : 37, c.width - 14, fits ? Type::Large : Type::Strong, c.accent(), middle);
        c.text(text(current_ + 1), 14, 70, c.width - 14, Type::Small, c.muted(), middle); return;
    }
    if (plain()) { for (int i = 0; i < plainLines; ++i) c.text(text(from() + i), 14, 9 + 20 * i, c.width - 14, Type::Small, c.text(), middle); return; }
    std::wstring title, line; explain(title, line);
    c.icon(Icon::Lyrics, 16, 14, 20, c.accent()); c.text(title, 46, 13, c.width - 14, Type::Body, c.text());
    c.lines(line, 16, 45, c.width - 14, 2, 18, Type::Small, c.muted());
}
std::wstring LyricsWindow::played() const {
    auto position = position_(), length = length_(); std::wstring text = view_.artist;
    if (position >= 0) text += (text.empty() ? L"" : L", ") + minutes(length > 0 ? std::min(position, length) : position) + (length > 0 ? L" / " + minutes(length) : L"");
    return text;
}
void LyricsWindow::update(const View& view) {
    view_ = view;
    if (!window_) return;
    parts.turn(on_, options_.on); parts.turn(inNotch_, options_.inNotch);
    current_ = -2; follow(); relayout(); name(); parts.redraw(lines_); parts.redraw(song_);
    if (options_.on && !view_.song.empty() && visible()) SetTimer(window_, Follow, 200, nullptr);
}
// What screen readers say: the line being sung, the lines in view, or why there are none.
void LyricsWindow::name() {
    std::wstring title, line; const auto& all = view_.lyrics.lines;
    if (timed()) title = current_ >= 0 && current_ < static_cast<int>(all.size()) ? all[current_].text : L"";
    else if (plain()) { for (int i = from(); i < std::min(static_cast<int>(all.size()), from() + plainLines); ++i) title += (title.empty() ? L"" : L"\n") + all[i].text; }
    else { explain(title, line); title += L". " + line; }
    parts.title(lines_, title); if (plain()) parts.redraw(lines_);
}
void LyricsWindow::follow() {
    auto text = view_.song.empty() ? std::wstring(L"Nothing is playing") : view_.song + L", " + played();
    if (windowText(song_) != text) { parts.title(song_, text); parts.redraw(song_); }
    if (!timed()) return;
    auto position = position_();
    int line = position < 0 ? -1 : lyricAt(view_.lyrics.lines, position + 150);
    if (line == current_) return;
    current_ = line; name(); parts.redraw(lines_);
}
void LyricsWindow::timer(UINT_PTR id) {
    if (id != Follow) return;
    if (!visible() || !options_.on || view_.song.empty()) { KillTimer(window_, Follow); return; }
    follow();
}
bool LyricsWindow::key(const MSG& message) {
    if (plain() && (message.wParam == VK_NEXT || message.wParam == VK_PRIOR)) {
        int last = rows().total - 2; // the last page of lyrics
        scrollTo(message.wParam == VK_PRIOR ? (from() > last ? last : from() - plainLines) : from() >= last ? last + 1 : std::min(last, from() + plainLines)); return true;
    }
    return Board::key(message);
}
void LyricsWindow::command(int id, int code) {
    if (code != BN_CLICKED) return;
    if (id == On) options_.on = ui::Parts::on(on_);
    else if (id == TurnOn) { options_.on = true; id = On; }
    else if (id == InNotch) options_.inNotch = ui::Parts::on(inNotch_);
    else return;
    changed_(id);
    if (id == On) { scrollTo(0); SetFocus(first()); }
}
}
