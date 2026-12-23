#pragma once
#include "board.h"
#include "../domain/prayer_log.h"
#include "../domain/tasbih.h"

namespace dayapp {
// The tasbih: a counter for the adhkar after prayer, or for any other. Kept offline in the data folder.
class DhikrWindow : public ui::Board {
public:
    explicit DhikrWindow(const std::wstring& directory);
    void load();                    // reads the saved count and adhkar.txt
    std::wstring state() const;
private:
    enum { Phrase = 901, Target, Count, Undo, Reset, Adhkar, FirstRow = 910 };
    static constexpr int listed = 3;
    std::wstring directory_;
    std::vector<Dhikr> phrases_;    // built-in, then adhkar.txt
    Tasbih tasbih_;
    int target_ = 33;               // the chosen target
    bool flash_ = false;            // the target was just reached
    HWND phrase_ = nullptr, targetChoice_ = nullptr, counter_ = nullptr, undo_ = nullptr, reset_ = nullptr;
    HWND steps_ = nullptr, rows_[listed]{}, adhkar_ = nullptr, about_ = nullptr;

    void make() override;
    Rows rows() const override { return {2, 1}; }
    void compose(int from) override;
    HWND first() override { return counter_; }
    void opened() override { refresh(); }
    void command(int id, int code) override;
    void timer(UINT_PTR id) override;
    bool key(const MSG& message) override;

    bool afterPrayer() const { return tasbih_.phrase() == Tasbih::afterPrayer; }
    const Dhikr& dhikr() const;
    int listStart() const;          // the first dhikr in the short list, with -1 for the one after prayer
    void choose(int phrase);
    void press();
    void save() const;
    void refresh();
    void openAdhkarFile();
    std::wstring adhkarFile() const { return directory_ + L"\\adhkar.txt"; }
    void drawCounter(ui::Canvas& c) const;
};

// Which of the five prayers were prayed, today and on the thirty days before. Kept offline in the data folder.
class PrayerLogWindow : public ui::Board {
public:
    explicit PrayerLogWindow(const std::wstring& directory);
    void load();
    std::wstring state() const;
private:
    enum { Week = 919, FirstPrayer = 920, FirstEarlier = 930, Earlier = 940, Later };
    static constexpr int prayers = prayer::PrayerLog::prayers;
    std::wstring directory_;
    prayer::PrayerLog log_;
    int day_ = 0;                   // the day on the second page
    HWND prayers_[prayers]{}, earlierPrayers_[prayers]{}, week_ = nullptr, streak_ = nullptr;
    HWND earlier_ = nullptr, later_ = nullptr, dayName_ = nullptr;

    void make() override;
    Rows rows() const override { return {2, 1}; }
    void compose(int from) override;
    HWND first() override { return prayers_[0]; }
    void opened() override;
    void command(int id, int code) override;
    void set(int day, int prayer, bool on); // saves at once
    void refresh();
};
}
