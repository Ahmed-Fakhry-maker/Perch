// Made by tools/generate_icon.py from resources/logo.svg. Do not edit by hand.
#pragma once

namespace dayapp { namespace ui { namespace logo {
// Curves on a 100 x 100 square: a start, then control, control, end.
const float Tile[][2] = {{23.f, 0.f}, {23.f, 0.f}, {77.f, 0.f}, {77.f, 0.f}, {89.703f, 0.f}, {100.f, 10.297f}, {100.f, 23.f}, {100.f, 23.f}, {100.f, 77.f}, {100.f, 77.f}, {100.f, 89.703f}, {89.703f, 100.f}, {77.f, 100.f}, {77.f, 100.f}, {23.f, 100.f}, {23.f, 100.f}, {10.297f, 100.f}, {0.f, 89.703f}, {0.f, 77.f}, {0.f, 77.f}, {0.f, 23.f}, {0.f, 23.f}, {0.f, 10.297f}, {10.297f, 0.f}, {23.f, 0.f}};
const float Farwing[][2] = {{58.f, 50.f}, {46.f, 46.f}, {36.4f, 34.f}, {36.9f, 17.4f}, {37.f, 16.1f}, {37.7f, 15.8f}, {38.8f, 16.3f}, {51.6f, 22.2f}, {62.f, 34.4f}, {61.f, 48.f}, {60.8f, 50.f}, {60.f, 50.6f}, {58.f, 50.f}};
const float Perch[][2] = {{23.f, 76.f}, {23.f, 76.f}, {77.f, 76.f}, {77.f, 76.f}, {78.657f, 76.f}, {80.f, 77.343f}, {80.f, 79.f}, {80.f, 79.f}, {80.f, 79.f}, {80.f, 79.f}, {80.f, 80.657f}, {78.657f, 82.f}, {77.f, 82.f}, {77.f, 82.f}, {23.f, 82.f}, {23.f, 82.f}, {21.343f, 82.f}, {20.f, 80.657f}, {20.f, 79.f}, {20.f, 79.f}, {20.f, 79.f}, {20.f, 79.f}, {20.f, 77.343f}, {21.343f, 76.f}, {23.f, 76.f}};
const float Body[][2] = {{80.4f, 37.2f}, {81.4f, 37.8f}, {81.4f, 39.f}, {80.5f, 39.6f}, {80.5f, 39.6f}, {74.3f, 44.f}, {74.3f, 44.f}, {74.f, 61.f}, {63.f, 72.f}, {47.f, 72.f}, {35.f, 72.f}, {23.5f, 66.f}, {17.4f, 56.4f}, {16.8f, 55.4f}, {17.2f, 54.9f}, {18.3f, 54.8f}, {34.5f, 53.4f}, {44.f, 46.6f}, {47.5f, 35.f}, {49.f, 29.f}, {54.f, 23.5f}, {61.5f, 23.5f}, {67.f, 23.5f}, {71.4f, 27.f}, {73.2f, 32.6f}};
const float Wing[][2] = {{56.6f, 57.2f}, {40.5f, 58.f}, {24.6f, 45.4f}, {20.1f, 22.6f}, {19.9f, 21.4f}, {20.4f, 20.9f}, {21.6f, 21.1f}, {41.f, 24.f}, {56.6f, 37.4f}, {58.8f, 54.6f}, {59.f, 56.4f}, {58.4f, 57.1f}, {56.6f, 57.2f}};
// A gradient from one point to another.
struct Paint { float x1, y1, x2, y2; COLORREF first, last; };
const Paint TilePaint = {20.f, 0.f, 80.f, 100.f, RGB(34, 52, 58), RGB(10, 17, 20)};
const Paint FarwingPaint = {38.f, 16.f, 60.f, 50.f, RGB(63, 185, 180), RGB(20, 99, 106)};
const Paint PerchPaint = {20.f, 79.f, 80.f, 79.f, RGB(47, 183, 166), RGB(201, 255, 240)};
const Paint BodyPaint = {72.f, 26.f, 26.f, 68.f, RGB(143, 245, 214), RGB(27, 143, 134)};
const Paint WingPaint = {22.f, 22.f, 58.f, 56.f, RGB(242, 255, 250), RGB(95, 220, 216)};
const float Eye[] = {64.2f, 34.8f, 2.8f}; // center and radius
const COLORREF EyeColor = RGB(13, 22, 25);
const float Mark[] = {49.2f, 47.4f, 72.f}; // the square around the bird: center and side
const int Small = 24; // pixels
const float SmallZoom = 1.18f, SmallEye = 4.4f;
} } }
