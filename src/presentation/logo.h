#pragma once
#include "../platform/windows_util.h"

namespace dayapp { namespace ui {
// The Perch logo: a bird above its perch, from resources/logo.svg. It moves by itself: a short flight, then a rest.
constexpr double LogoFlight = 1500; // milliseconds
constexpr double LogoCycle = 4200;  // from one flight to the next
constexpr UINT LogoFrame = 45; // Windows rounds this to about 21 frames a second

// Starts a flight. Every logo on screen shows the same moment of it.
void flyLogo();
// Milliseconds into the flight, or LogoFlight at rest.
double logoTime();
inline bool logoFlying() { return logoTime() < LogoFlight; }

// Without a tile, for surfaces Perch paints itself. In color on a dark background. Otherwise the bird is
// drawn in the foreground color, and the eye and wing edge show what is behind it.
void brandMark(HDC dc, float x, float y, float size, COLORREF foreground, COLORREF behind, double time = logoTime());
// The app icon at one moment of the flight, for the tray. The caller destroys it. Null when Windows cannot make it.
HICON brandIcon(int size, double time = logoTime());
} }
