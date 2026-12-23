#include "companions.h"
#include "lyrics_window.h"
#include "theme.h"
#include "../platform/web_get.h"
#include "../platform/worker.h"
#include <map>
#include <mutex>

namespace dayapp {
namespace {
enum Feature { OpenLyrics = 1600, ToggleLyricsNotch };
constexpr UINT lyricsMessage = WM_APP + 240; // the worker has an answer
constexpr std::uint64_t retryAfter = 60000;
using Get = std::function<WebAnswer(const std::wstring&, const std::wstring&)>;
struct Song {
    std::wstring title, artist, album;
    std::int64_t durationMs = 0;
    std::wstring key() const { return title.empty() ? std::wstring() : title + L'\x1F' + artist; }
};
struct Lookup { std::wstring key, error; FoundLyrics lyrics; };
// LRCLIB: the exact record when the length is known, then a search by title and singer, then the
// words of the title, as video sites name songs. One request at a time, with a pause between, as it asks.
Lookup lookUp(const Song& song, const Get& get) {
    Lookup result; result.key = song.key();
    bool reached = false, busy = false;
    double seconds = song.durationMs / 1000.0;
    auto ask = [&](const std::wstring& path) {
        if (reached) Sleep(300);
        WebAnswer answer = get(L"lrclib.net", path);
        if (answer.status) reached = true;
        if (answer.status == 429) busy = true;
        return answer.status == 200 ? parseLyrics(answer.body, seconds) : FoundLyrics();
    };
    auto title = L"track_name=" + urlEncode(song.title), artist = L"&artist_name=" + urlEncode(song.artist);
    FoundLyrics found;
    if (!song.artist.empty() && seconds >= 1 && seconds <= 3600)
        found = ask(L"/api/get?" + title + artist + (song.album.empty() ? L"" : L"&album_name=" + urlEncode(song.album)) + L"&duration=" + number(static_cast<int>(seconds + .5)));
    if (!found.found && !busy) found = ask(L"/api/search?" + title + (song.artist.empty() ? L"" : artist));
    auto words = searchWords(song.title);
    if (words.find(L" - ") == std::wstring::npos && !song.artist.empty()) words += L" " + song.artist;
    if (!found.found && !busy && !words.empty()) found = ask(L"/api/search?q=" + urlEncode(words));
    result.lyrics = found;
    if (!found.found) result.error = busy ? L"LRCLIB is busy. Perch tries again in a minute." : !reached ? L"No answer from lrclib.net. Perch tries again in a minute." : L"";
    return result;
}
// What tests get instead of LRCLIB: timed lyrics for the stand-in song, and nothing for others.
WebAnswer standInLyrics(const std::wstring&, const std::wstring& path) {
    WebAnswer answer;
    if (path.find(L"track_name=Stand-in%20song") == std::wstring::npos) { answer.status = 404; return answer; }
    answer.status = 200;
    answer.body = R"({"trackName":"Stand-in song","artistName":"Stand-in singer","duration":60,"instrumental":false,)"
                  R"("plainLyrics":"Stand-in line one\nStand-in line two","syncedLyrics":"[00:00.00] Stand-in line one\n[00:02.00] Stand-in line two\n[00:30.00] Stand-in line three"})";
    return answer;
}
class LyricsCompanion : public Companion {
    LyricsWindow::Options options_;
    LyricsWindow::View view_;
    Get get_;
    LyricsWindow window_;
    Song song_;
    bool playing_ = false;
    std::int64_t elapsedMs_ = -1;
    std::uint64_t sampledAt_ = 0, retryAt_ = 0, standInFrom_ = 0;
    bool standIn_ = false;
    std::map<std::wstring, FoundLyrics> found_; // this session's answers, by song
    std::wstring asking_;
    std::mutex mutex_;
    std::unique_ptr<Lookup> answer_;
    std::unique_ptr<Worker> worker_; // made on first use
public:
    explicit LyricsCompanion(CompanionContext& context)
        : Companion(context), get_(context.options.network ? Get([](const std::wstring& host, const std::wstring& path) { return webGet(host, path, 512 * 1024); }) : Get(standInLyrics)),
          window_(options_, [this](int id) { changed(id); }, [this] { return position(); }, [this] { return song_.durationMs; }) {
        // Tests: a song that plays while lyrics are on, as the real notch would show one
        standIn_ = !context.options.network && GetEnvironmentVariableW(L"PERCH_STANDIN_SONG", nullptr, 0) > 0;
    }
    ~LyricsCompanion() override { worker_.reset(); }
    void start() override {
        options_.on = context_.store.flag(L"Lyrics", false);
        options_.inNotch = context_.store.flag(L"LyricsInNotch", true);
    }
    std::int64_t position() const {
        if (elapsedMs_ < 0) return -1;
        return elapsedMs_ + (playing_ ? static_cast<std::int64_t>(GetTickCount64() - sampledAt_) : 0);
    }
    void changed(int id) {
        context_.store.set(L"Lyrics", options_.on ? 1 : 0);
        context_.store.set(L"LyricsInNotch", options_.inNotch ? 1 : 0);
        if (id == 1601 && !options_.on) { found_.clear(); view_ = LyricsWindow::View(); song_ = Song(); standInFrom_ = 0; } // nothing kept once off
        window_.update(view_);
        context_.host.extrasChanged();
    }
    // The song changed, or an answer came: show what is known and ask for what is not.
    void refresh() {
        view_.song = song_.title; view_.artist = song_.artist;
        auto known = found_.find(song_.key());
        if (song_.key().empty()) { view_.lyrics = FoundLyrics(); view_.missing = false; view_.fetching = false; view_.error.clear(); }
        else if (known != found_.end()) { view_.lyrics = known->second; view_.missing = !known->second.found; view_.fetching = false; view_.error.clear(); }
        else {
            view_.lyrics = FoundLyrics(); view_.missing = false;
            if (asking_.empty() && GetTickCount64() >= retryAt_) ask();
            view_.fetching = !asking_.empty();
        }
        window_.update(view_);
    }
    void ask() {
        if (!worker_) worker_.reset(new Worker);
        asking_ = song_.key();
        Song song = song_;
        HWND target = context_.messages;
        worker_->post([this, song, target] {
            std::unique_ptr<Lookup> answer(new Lookup(lookUp(song, get_)));
            { std::lock_guard<std::mutex> lock(mutex_); answer_ = std::move(answer); }
            if (target) PostMessageW(target, lyricsMessage, 0, 0);
        });
    }
    bool message(UINT message, WPARAM, LPARAM, LRESULT& result) override {
        if (message != lyricsMessage) return false;
        result = 0;
        std::unique_ptr<Lookup> answer;
        { std::lock_guard<std::mutex> lock(mutex_); answer = std::move(answer_); }
        asking_.clear();
        if (!answer || !options_.on) return true;
        if (answer->error.empty()) {
            if (found_.size() >= 50) found_.erase(found_.begin());
            found_[answer->key] = answer->lyrics;
        } else retryAt_ = GetTickCount64() + retryAfter; // a lost connection or a busy LRCLIB: not remembered as missing
        refresh(); // the song may have changed while it asked
        if (!answer->error.empty() && answer->key == song_.key()) { view_.error = answer->error; window_.update(view_); }
        context_.host.extrasChanged();
        return true;
    }
    void tick() override {
        if (options_.on && !song_.key().empty() && asking_.empty() && !found_.count(song_.key()) && retryAt_ && GetTickCount64() >= retryAt_) { retryAt_ = 0; view_.error.clear(); refresh(); }
    }
    void snapshot(NotchSnapshot& s) override {
        if (!options_.on) return;
        if (standIn_) {
            auto now = GetTickCount64();
            if (!standInFrom_) standInFrom_ = now;
            s.media = s.mediaPlaying = s.mediaTimed = true; s.mediaVideo = false;
            s.mediaTitle = L"Stand-in song"; s.mediaArtist = L"Stand-in singer"; s.mediaAlbum.clear();
            s.mediaDurationMs = 60000; s.mediaElapsedMs = static_cast<std::int64_t>((now - standInFrom_) % 60000);
        }
        Song now;
        if (s.media) { now.title = s.mediaTitle; now.artist = s.mediaArtist; now.album = s.mediaAlbum; now.durationMs = s.mediaDurationMs; }
        bool different = now.key() != song_.key();
        song_ = now;
        playing_ = s.media && s.mediaPlaying;
        elapsedMs_ = s.media && s.mediaTimed ? s.mediaElapsedMs : -1;
        sampledAt_ = GetTickCount64();
        if (different) { view_.error.clear(); refresh(); } // not extrasChanged(): the notch is asking for this snapshot now
        if (!options_.inNotch || !s.media || !view_.lyrics.timed || elapsedMs_ < 0) return;
        int line = lyricAt(view_.lyrics.lines, elapsedMs_ + 500); // the closed notch moves once a second, so half a second early
        if (line < 0 || view_.lyrics.lines[line].text.empty()) return;
        s.mediaLine = view_.lyrics.lines[line].text; // only the closed notch shows it; the open notch keeps the title
    }
    std::wstring state() const {
        if (!options_.on) return L"Off";
        if (song_.key().empty()) return L"Nothing playing";
        return view_.lyrics.timed ? L"Following " + song_.title : view_.lyrics.found ? L"Found" : view_.fetching ? L"Looking" : L"";
    }
    void features(std::vector<NotchFeature>& list) const override {
        list.push_back(feature(OpenLyrics, ui::Icon::Lyrics, NotchCategory::Pc, L"Lyrics",
            L"song music words sing karaoke lrc lrclib \u0643\u0644\u0645\u0627\u062A \u0623\u063A\u0646\u064A\u0629", state()).tile(2, L"Lyrics", true));
        list.push_back(feature(ToggleLyricsNotch, ui::Icon::NotchLyrics, NotchCategory::Settings, L"Lyrics in the notch",
            L"song line closed sing karaoke \u0643\u0644\u0645\u0627\u062A", options_.on ? onOff(options_.inNotch) : L"Lyrics are off"));
    }
    bool run(int id) override {
        if (id == OpenLyrics) { context_.show(window_, OpenLyrics); return true; }
        if (id == ToggleLyricsNotch) {
            if (!options_.on) { context_.show(window_, OpenLyrics); return true; } // turned on there, with what it sends explained
            options_.inNotch = !options_.inNotch;
            context_.store.set(L"LyricsInNotch", options_.inNotch ? 1 : 0);
            context_.host.extrasNotice(options_.inNotch ? L"The closed notch shows the line being sung." : L"The closed notch shows the song's title again.", false);
            window_.update(view_);
            context_.host.extrasChanged();
            return true;
        }
        return false;
    }
    bool translate(MSG& message) override { return window_.translate(message); }
    void stop() override { worker_.reset(); }
};
}
std::unique_ptr<Companion> makeLyricsCompanion(CompanionContext& context) { return std::unique_ptr<Companion>(new LyricsCompanion(context)); }
}
