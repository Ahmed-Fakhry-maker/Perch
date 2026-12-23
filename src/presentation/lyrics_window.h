#pragma once
#include "board.h"
#include "../infrastructure/lyrics_json.h"
#include <cstdint>
#include <functional>

namespace dayapp {
// Lyrics for the music another app plays, from LRCLIB, once turned on. Timed lyrics follow the song.
class LyricsWindow : public ui::Board {
public:
    struct Options { bool on = false, inNotch = true; };
    struct View { std::wstring song, artist, error; bool fetching = false, missing = false; FoundLyrics lyrics; };
    // position: how far the song has played, in ms, or -1 when that is unknown; length: how long it is, or 0
    LyricsWindow(Options& options, std::function<void(int)> changed, std::function<std::int64_t()> position, std::function<std::int64_t()> length);
    void update(const View& view);
private:
    enum { On = 1601, InNotch, TurnOn, Follow = 1 };
    static constexpr int plainLines = 4; // of lyrics without times, which scroll by hand
    Options& options_;
    std::function<void(int)> changed_;
    std::function<std::int64_t()> position_, length_;
    View view_;
    int current_ = -2;
    HWND on_ = nullptr, turnOn_ = nullptr, intro_ = nullptr, about_ = nullptr, lines_ = nullptr, song_ = nullptr, inNotch_ = nullptr;

    void make() override;
    Rows rows() const override;
    void compose(int from) override;
    HWND first() override { return options_.on ? inNotch_ : turnOn_; }
    void opened() override { scrollTo(0); update(view_); }
    void command(int id, int code) override;
    void timer(UINT_PTR id) override;
    bool key(const MSG& message) override;
    void paged() override { if (lines_) name(); }
    void follow();
    void name();
    void drawLines(ui::Canvas& c) const;
    std::wstring played() const; // the artist, and how far the song is
    void explain(std::wstring& title, std::wstring& line) const; // what to say when there are no lyrics
    bool timed() const { return options_.on && view_.lyrics.timed && !view_.song.empty(); }
    bool plain() const { return options_.on && view_.lyrics.found && !view_.lyrics.timed && !view_.lyrics.instrumental && !view_.song.empty(); }
};
}
