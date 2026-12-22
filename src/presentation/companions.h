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
std::unique_ptr<Companion> makeClipboardCompanion(CompanionContext& context); // 1200: clipboard history, in memory only
std::unique_ptr<Companion> makeDownloadsCompanion(CompanionContext& context); // 1300: a card when a download finishes
std::unique_ptr<Companion> makeCaptureCompanion(CompanionContext& context);   // 1400: snipping, and text read from the screen
std::unique_ptr<Companion> makeWeatherCompanion(CompanionContext& context);  // 1500: weather for the prayer city (opt-in, online)
std::unique_ptr<Companion> makeLyricsCompanion(CompanionContext& context);   // 1600: lyrics for the music that plays (opt-in, online)
std::unique_ptr<Companion> makeDockCompanion(CompanionContext& context);     // 1800: the dock, and hiding the taskbar
std::unique_ptr<Companion> makeBirdCompanion(CompanionContext& context);     // 1700: Perch's bird on the closed notch (last: it reacts to the others)
}
