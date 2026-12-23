#pragma once
#include "board.h"
#include "../domain/system_readings.h"
#include <cstdint>
#include <functional>

namespace dayapp {
// What the computer is doing, and how Perch speaks about the battery.
class SystemWindow : public ui::Board {
public:
    struct Options { bool batteryWarnings = true, chargerPeeks = true, inNotch = false; };
    SystemWindow(Options& options, std::function<void()> changed);
    void update(const Readings& readings); // a new reading, about once a second
private:
    enum { Warn = 1120, Peeks, InNotch, TaskManager };
    enum { Cpu, Memory, Network, Power, FirstDrive };
    static constexpr int meters = FirstDrive + 8, inRow = 5;
    static constexpr std::size_t remembered = 30; // readings in a graph
    Options& options_;
    std::function<void()> changed_;
    Readings readings_;
    std::vector<double> history_[3];             // processor and memory in shares, network in bytes a second
    std::uint64_t updatedAt_ = 0;
    std::vector<int> order_;                     // the meters there are, as they stand in the row
    HWND meter_[meters]{}, warn_ = nullptr, peeks_ = nullptr, inNotch_ = nullptr, taskManager_ = nullptr, about_ = nullptr;

    void make() override;
    Rows rows() const override { return {pages() + 1, 1}; }
    void compose(int from) override;
    HWND first() override { return window_; }    // nothing to press on the first page; the keys still turn it
    void opened() override;
    void command(int id, int code) override;
    int pages() const { return std::max(1, (static_cast<int>(order_.size()) + inRow - 1) / inRow); }
    std::vector<int> present() const;
    void refresh();
    // What a meter says in short and in full, and how full its bar is.
    void describe(int meter, std::wstring& name, std::wstring& value, std::wstring& full, double& share, bool& warning) const;
    void drawMeter(ui::Canvas& c, int meter) const;
};
}
