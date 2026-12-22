#pragma once
#include "companion.h"
#include <memory>

namespace dayapp {
// Each area of companion features, in the order its entries join the notch's feature list.
std::unique_ptr<Companion> makePrayerCompanion(CompanionContext& context);  // 700: tasbih, prayer log, Ramadan
std::unique_ptr<Companion> makeTimersCompanion(CompanionContext& context);  // 800: timers, water, keep awake, week number
std::unique_ptr<Companion> makeSystemCompanion(CompanionContext& context);  // 900: processor, memory, drives, network, battery
std::unique_ptr<Companion> makeSoundCompanion(CompanionContext& context);   // 1000: volume, output, microphone, privacy dot
std::unique_ptr<Companion> makeQuickCompanion(CompanionContext& context);   // 1100: brightness, Wi-Fi, Bluetooth
}
