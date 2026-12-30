// Clock rollback detection (see clock_guard.hpp).
#include "afterglow/clock_guard.hpp"

#include <algorithm>

namespace afterglow {

ClockCheck checkClock(std::int64_t nowUnix, std::int64_t highWaterUnix,
                      std::int64_t tokenIssuedAtUnix) noexcept {
    const bool behindMark = highWaterUnix > 0 && nowUnix < highWaterUnix - kMaxClockSkewSeconds;
    const bool behindToken =
        tokenIssuedAtUnix > 0 && nowUnix < tokenIssuedAtUnix - kMaxClockSkewSeconds;
    return behindMark || behindToken ? ClockCheck::RolledBack : ClockCheck::Ok;
}

std::int64_t advanceHighWater(std::int64_t highWaterUnix, std::int64_t nowUnix) noexcept {
    return nowUnix > highWaterUnix ? nowUnix : highWaterUnix;
}

std::int64_t paceFloor(ClockPace& pace, std::int64_t wallUnix, std::int64_t monoMs) noexcept {
    const auto anchor = [&] {
        pace.anchored = true;
        pace.wallAt = wallUnix;
        pace.monoAtMs = monoMs;
    };
    if (!pace.anchored || monoMs < pace.monoAtMs) {
        anchor();
        return 0;
    }
    // Whole seconds of each: an honest clock is then never behind (floor(a) + floor(b) is at
    // most floor(a + b)), so the reference moves on every reading and rounding never adds up.
    const std::int64_t elapsed = (monoMs - pace.monoAtMs) / 1000;
    const std::int64_t expected = pace.wallAt + elapsed;
    if (wallUnix >= expected) {
        anchor(); // in step, or ahead: asleep, or set forward
        return wallUnix;
    }
    return expected - elapsed / kPaceAllowanceDivisor;
}

std::int64_t secondsSince(const Moment& then, const Moment& now) noexcept {
    const std::int64_t counted = (now.monoMs - then.monoMs) / 1000;
    const std::int64_t shown = now.wallUnix - then.wallUnix;
    return std::max({counted, shown, std::int64_t{0}});
}

} // namespace afterglow
