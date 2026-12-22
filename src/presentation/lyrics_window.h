#pragma once
#include "panel.h"
#include "../infrastructure/lyrics_json.h"
#include <cstdint>
#include <functional>

namespace dayapp {
// Lyrics for the music another app plays, from LRCLIB, once turned on. Timed lyrics follow the song.
class LyricsWindow : public ui::Panel {
public:
    struct Options { bool on = false, inNotch = true; };
    struct View { std::wstring song, artist, error; bool fetching = false, missing = false; FoundLyrics lyrics; };
    // position: how far the song has played, in ms, or -1 when that is unknown
    LyricsWindow(Options& options, std::function<void(int)> changed, std::function<std::int64_t()> position);
    void update(const View& view);
private:
    enum { On = 1601, InNotch, Lines = 1610, Plain, Follow = 1, rows = 7 };
    Options& options_;
    std::function<void(int)> changed_;
    std::function<std::int64_t()> position_;
    View view_;
    int current_ = -2;
    bool laidTimed_ = false, laidPlain_ = false; // what arrange() last made room for
    std::wstring plainFor_;                      // the song whose plain lyrics the field holds
    HWND title_ = nullptr, on_ = nullptr, about_ = nullptr, song_ = nullptr, lines_ = nullptr, plain_ = nullptr, inNotch_ = nullptr, status_ = nullptr;

    void build() override;
    int arrange(int width) override;
    HWND first() override { return on_; }
    void opened() override;
    void command(int id, int code) override;
    void timer(UINT_PTR id) override;
    bool draw(const DRAWITEMSTRUCT& item) override;
    void follow();
    bool timed() const { return options_.on && view_.lyrics.timed && !view_.song.empty(); }
    bool plain() const { return options_.on && view_.lyrics.found && !view_.lyrics.timed && !view_.lyrics.instrumental && !view_.song.empty(); }
};
}
