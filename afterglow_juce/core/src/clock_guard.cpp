// Clock rollback detection (see clock_guard.hpp).
#include "afterglow/clock_guard.hpp"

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

} // namespace afterglow
