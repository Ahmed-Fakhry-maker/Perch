#include "../src/domain/slide.h"
#include <iostream>
#include <stdexcept>

using namespace dayapp;
namespace {
int checks = 0;
void expect(bool value, const char* message) { ++checks; if (!value) throw std::runtime_error(message); }
bool near(double a, double b) { return std::fabs(a - b) < 1e-9; }
}
int main() {
    try {
        Slide in{0, 1};
        expect(near(in.shown(0), 0) && near(in.shown(Slide::length), 1) && near(in.shown(5000), 1), "sliding in starts out of sight and ends in place");
        expect(in.shown(Slide::length / 2) > .5, "it moves fast first and settles gently");
        for (double t = 10; t <= Slide::length; t += 10) expect(in.shown(t) >= in.shown(t - 10), "and never moves back");
        expect(!in.done(Slide::length - 1) && in.done(Slide::length), "the whole way takes the whole length");
        Slide out{1, 0};
        expect(near(out.shown(0), 1) && near(out.shown(Slide::length), 0), "sliding out ends out of sight");
        Slide back{.4, 1};
        expect(near(back.span(), Slide::length * .6) && near(back.shown(0), .4) && back.done(Slide::length * .6), "turning back midway starts from where it is and takes its share of the time");
        Slide still{1, 1};
        expect(still.done(0) && near(still.shown(0), 1), "a slide to where it already is ends at once");
        expect(Slide::offset(1, 60) == 0 && Slide::offset(0, 60) == 60 && Slide::offset(.5, 61) == 31, "out of place by the part not shown");
        std::cout << "PASS: " << checks << " slide checks (sliding in and out, turning back).\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL after " << checks << ": " << error.what() << "\n";
        return 1;
    }
}
