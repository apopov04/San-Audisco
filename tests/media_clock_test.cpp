#include "bridge/media_clock.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>

using namespace std::chrono_literals;
using bridge::MediaClock;

void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

int main() {
    const MediaClock::Time origin{};
    MediaClock clock(origin);
    // A worker that wakes 40 ms late still has eight buffered blocks.
    // Repeated stalls must neither lose those blocks nor add time twice.
    std::uint64_t block = 0;
    for (int cycle = 0; cycle < 100; ++cycle) {
        const auto wake = clock.deadline() + 40ms;
        for (int i = 0; i <= 8; ++i) {
            check(clock.beginBlock(wake) == 240 * block, "timestamp gap during catch-up");
            ++block;
            check(clock.deadline() == origin + 5ms * block, "worker drifted from capture");
        }
        check(clock.deadline() == wake + 5ms, "worker did not return to normal cadence");
    }
    // A real suspension skips whole missing packets without replaying them.
    const auto resumed = clock.deadline() + 302ms;
    block += 60;
    check(clock.beginBlock(resumed) == block * 240, "missing suspension gap");
    check(clock.deadline() == resumed + 3ms, "lost fractional deadline");
    check(clock.beginBlock(clock.deadline()) == (block + 1) * 240, "gap repeated");
}
