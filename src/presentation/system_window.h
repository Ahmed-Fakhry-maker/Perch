#pragma once
#include "panel.h"
#include "../domain/system_readings.h"
#include <functional>

namespace dayapp {
// What the computer is doing, and how Perch speaks about the battery.
class SystemWindow : public ui::Panel {
public:
    struct Options { bool batteryWarnings = true, chargerPeeks = true, inNotch = false; };
    SystemWindow(Options& options, std::function<void()> changed);
    void update(const Readings& readings);
private:
    enum { Meter = 1101, Warn = 1120, Peeks, InNotch, TaskManager };
    enum { Cpu, Memory, Network, Power, FirstDrive };
    static constexpr int meters = FirstDrive + 8;
    Options& options_;
    std::function<void()> changed_;
    Readings readings_;
    HWND title_ = nullptr, meter_[meters]{}, optionsTitle_ = nullptr, warn_ = nullptr, peeks_ = nullptr, inNotch_ = nullptr, taskManager_ = nullptr, status_ = nullptr;
    int drives_ = -1;
    bool battery_ = false;

    void build() override;
    int arrange(int width) override;
    HWND first() override { return battery_ ? warn_ : inNotch_; } // never a disabled control
    void opened() override;
    void command(int id, int code) override;
    bool draw(const DRAWITEMSTRUCT& item) override;
    // What a meter says, and how full its bar is (-1 for none).
    void describe(int meter, std::wstring& name, std::wstring& value, double& fraction, bool& warning) const;
};
}
