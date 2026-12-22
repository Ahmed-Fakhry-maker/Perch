// Timed lyrics files, LRCLIB answers and the words searched for. No network.
#include "../src/infrastructure/lyrics_json.h"
#include <iostream>

using namespace dayapp;
namespace {
int checks = 0;
void expect(bool ok, const char* message) { ++checks; if (!ok) throw std::runtime_error(message); }
void timed() {
    auto lines = parseLrc(L"[ar:Someone]\r\n[ti:A song]\r\n[00:12.50]Second line\r\n[00:01.00] First line \r\n[00:20.00][01:05.25]Chorus\r\n[00:30.00]\r\nNo time here\r\n[bad]Ignored too");
    expect(lines.size() == 5, "Only timed lines are kept, each time of a line once");
    expect(lines[0].ms == 1000 && lines[0].text == L"First line", "In time order, trimmed");
    expect(lines[1].ms == 12500 && lines[2].ms == 20000 && lines[2].text == L"Chorus" && lines[4].ms == 65250 && lines[4].text == L"Chorus", "A line may come back");
    expect(lines[3].ms == 30000 && lines[3].text.empty(), "An empty line is a pause");
    auto sooner = parseLrc(L"[offset:+500]\n[00:01.00]One\n[00:00.20]Zero");
    expect(sooner[0].ms == 0 && sooner[1].ms == 500, "A positive offset shows lines sooner, never before the start");
    expect(parseLrc(L"[00:01.5]Short\n[1:02]No hundredths").size() == 2 && parseLrc(L"[00:01.5]Short")[0].ms == 1500, "Short times are read too");
    expect(parseLrc(L"").empty() && parseLrc(L"just words\nand more").empty(), "Untimed text has no timed lines");
    expect(lyricAt(lines, 0) == -1 && lyricAt(lines, 999) == -1 && lyricAt(lines, 1000) == 0 && lyricAt(lines, 12499) == 0 && lyricAt(lines, 12500) == 1, "The line being sung");
    expect(lyricAt(lines, 99999) == 4 && lyricAt({}, 5000) == -1 && lyricAt(plainLines(L"a\nb"), 5000) == -1, "After the last line; and none without times");
    auto plain = plainLines(L"One\r\nTwo\n\nFour");
    expect(plain.size() == 4 && plain[1].text == L"Two" && plain[2].text.empty() && plain[0].ms == -1, "Plain lyrics, line by line");
}
void answers() {
    auto record = parseLyrics(R"({"id":1,"trackName":"Song","artistName":"Singer","duration":200,"instrumental":false,"plainLyrics":"One\nTwo","syncedLyrics":"[00:01.00]One\n[00:03.00]Two"})");
    expect(record.found && record.timed && record.lines.size() == 2 && record.lines[1].text == L"Two", "A record with timed lyrics");
    auto plain = parseLyrics(R"({"plainLyrics":"Only words\nhere","syncedLyrics":null})");
    expect(plain.found && !plain.timed && plain.lines.size() == 2, "Plain lyrics when there are no times");
    auto instrumental = parseLyrics(R"({"instrumental":true,"plainLyrics":null,"syncedLyrics":null})");
    expect(instrumental.found && instrumental.instrumental && instrumental.lines.empty(), "Instrumental music");
    expect(!parseLyrics(R"({"code":404,"name":"TrackNotFound"})").found && !parseLyrics("Not JSON").found && !parseLyrics("[]").found, "Nothing found");
    auto search = parseLyrics(R"([{"duration":100,"plainLyrics":"Wrong length, plain"},{"duration":100,"syncedLyrics":"[00:01.00]Wrong length"},)"
                              R"({"duration":201,"plainLyrics":"Right length, plain"},{"duration":199.5,"syncedLyrics":"[00:01.00]Right length"}])", 200);
    expect(search.timed && search.lines[0].text == L"Right length", "Timed lyrics of the same length win");
    auto unknown = parseLyrics(R"([{"duration":100,"plainLyrics":"Plain"},{"duration":300,"syncedLyrics":"[00:01.00]Timed"}])");
    expect(unknown.timed && unknown.lines[0].text == L"Timed", "Without a length, timed lyrics win");
    expect(parseLyrics(R"([{"instrumental":true},{"duration":200,"plainLyrics":"Words"}])", 0).lines.size() == 1, "Lyrics before instrumental");
    auto arabic = parseLyrics("{\"syncedLyrics\":\"[00:01.00]\xD9\x8A\xD8\xA7 \xD9\x84\xD9\x8A\xD9\x84\"}");
    expect(arabic.timed && arabic.lines[0].text == L"\u064A\u0627 \u0644\u064A\u0644", "Any language");
}
void words() {
    expect(searchWords(L"Singer - Song (Official Video) [4K]") == L"Singer - Song", "Video titles lose their brackets");
    expect(searchWords(L"Song | Channel Name") == L"Song" && searchWords(L"  \"Song\"   name ") == L"Song name", "and the uploader, quotes and extra spaces");
    expect(searchWords(L"(Live)") == L"" && searchWords(L"A (b [c] d) e") == L"A e", "Nested brackets");
}
}
int main() {
    try {
        timed(); answers(); words();
        std::cout << "PASS: " << checks << " lyrics checks (timed lyrics, saved LRCLIB answers; no network).\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL after " << checks << ": " << error.what() << "\n";
        return 1;
    }
}
