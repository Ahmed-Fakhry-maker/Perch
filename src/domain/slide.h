#pragma once
#include <cmath>

namespace dayapp {
// Sliding in from a screen edge and back out: the notch from the top, the dock from the bottom.
// Shown is 0 out of sight and 1 in place. A slide that turns back midway starts from where it is,
// and takes only the time its share of the way needs. Times are milliseconds.
struct Slide {
    static constexpr double length = 200; // the whole way
    double from = 1, to = 1;
    // Starts fast and settles gently.
    static double ease(double t) { t = t < 0 ? 0 : t > 1 ? 1 : t; double rest = 1 - t; return 1 - rest * rest * rest; }
    double span() const { return length * std::fabs(to - from); }
    bool done(double elapsed) const { return elapsed >= span(); }
    double shown(double elapsed) const { return done(elapsed) ? to : from + (to - from) * ease(elapsed / span()); }
    // How far from its place, in pixels, over a way of `distance` pixels.
    static long offset(double shown, long distance) { return std::lround((1 - shown) * distance); }
};
}
