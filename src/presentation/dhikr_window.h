#pragma once
#include "panel.h"
#include "../domain/prayer_log.h"
#include "../domain/tasbih.h"

namespace dayapp {
// Tasbih and the prayer log, in one tool. Both are kept offline in the data folder.
class DhikrWindow : public ui::Panel {
public:
    explicit DhikrWindow(const std::wstring& directory);
    void load();                    // reads the saved count, the log and adhkar.txt
    void showLog();                 // once shown: brings the prayer log into view
    std::wstring tasbihState() const;
    std::wstring logState() const;
    const prayer::PrayerLog& log() const { return log_; }
    void setPrayed(int day, int prayer, bool on); // saves at once
    static int today();             // the local civil day
private:
    enum { Phrase = 901, Target, Count, Undo, Reset, Adhkar, Earlier, Later, Week, FirstPrayer = 920 };
    std::wstring directory_;
    std::vector<Dhikr> phrases_;    // built-in, then adhkar.txt
    Tasbih tasbih_;
    int target_ = 33, day_ = 0;     // the chosen target, and the day shown in the log
    prayer::PrayerLog log_;
    bool flash_ = false;            // the target was just reached
    HWND phrase_ = nullptr, target_choice_ = nullptr, counter_ = nullptr, undo_ = nullptr, reset_ = nullptr, stats_ = nullptr;
    HWND adhkarNote_ = nullptr, adhkar_ = nullptr, logTitle_ = nullptr, earlier_ = nullptr, later_ = nullptr, dayLabel_ = nullptr;
    HWND prayers_[prayer::PrayerLog::prayers]{}, week_ = nullptr, streak_ = nullptr;

    void build() override;
    int arrange(int width) override;
    HWND first() override { return counter_; }
    void opened() override;
    void command(int id, int code) override;
    void timer(UINT_PTR id) override;
    bool key(const MSG& message) override;
    bool draw(const DRAWITEMSTRUCT& item) override;

    const Dhikr& dhikr() const;
    int chosenTarget() const;
    void press();
    void saveTasbih() const;
    void saveLog() const;
    void refresh();
    void openAdhkarFile();
    std::wstring adhkarFile() const { return directory_ + L"\\adhkar.txt"; }
    void drawCounter(const DRAWITEMSTRUCT& item);
    void drawWeek(const DRAWITEMSTRUCT& item);
    void pickWeekDay();
};
}
