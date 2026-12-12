#pragma once
#include <chrono>
#include <cstdint>

namespace bridge {
// One worker iteration consumes one 240-frame block. Advance the packet
// timestamp AND the wakeup deadline together, including after a late wakeup.
class MediaClock {
public:
    using Time = std::chrono::steady_clock::time_point;
    explicit MediaClock(Time start) noexcept : next_(start) {}

    std::uint64_t beginBlock(Time now) noexcept {
        // Catch up at most twelve buffered blocks. A longer suspension must
        // leave a real gap instead of sending a burst of stale audio.
        const auto overdue = (now - next_) / period;
        if (overdue > 12) {
            next_ += overdue * period;
            sample_ += static_cast<std::uint64_t>(overdue) * frames;
        }
        const auto timestamp = sample_;
        next_ += period;
        sample_ += frames;
        return timestamp;
    }

    Time deadline() const noexcept { return next_; }

private:
    static constexpr auto period = std::chrono::milliseconds(5);
    static constexpr std::uint64_t frames = 240;
    Time next_;
    std::uint64_t sample_ = 0;
};
} // namespace bridge
