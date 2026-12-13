#pragma once
#include "windows_util.h"
#include "../application/power_schedule.h"

namespace dayapp {
class WindowsPowerGateway : public PowerGateway {
    HANDLE reservation_ = nullptr;
public:
    ~WindowsPowerGateway() override;
    void prepare() override;
    void release() noexcept override;
    void start(PowerAction action) override;
};
}
