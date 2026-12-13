#pragma once
// Force-included by the build. GDI+ headers expect min/max, which NOMINMAX removes.
#include <algorithm>
#include <cstring>
namespace Gdiplus { using std::min; using std::max; }
