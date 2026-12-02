/// @file clock_guard.hpp
/// Detects a clock set back to stretch an offline licence, a trial or a grace period.
///
/// Offline decisions (expiry, grace, trial end) run on the local wall clock, which a user can
/// set back for one process (RunAsDate, libfaketime) behind a firewall. The guard keeps a
/// high-water mark: the latest wall-clock time this device has seen, stored in the licence
/// file. A clock earlier than the mark, or earlier than the issue time of the token in hand,
/// by more than kMaxClockSkewSeconds is a rollback: the controller applies ClockRolledBack,
/// which ends offline trust until a fresh server reply.
///
/// The controller:
/// - on every check and every save, stores advanceHighWater(mark, now) when checkClock is Ok;
/// - on a fresh server token, stores the token's iat (server time) as the new mark, so a clock
///   that once ran fast and was corrected does not count as a rollback forever.
///
/// Pure: no clock reads, no IO, noexcept.
#pragma once

#include <cstdint>

namespace afterglow {

/// Allowed difference between client and server clocks. Equals the server's own allowance;
/// the shared token vectors pin both (max_clock_skew_seconds).
constexpr std::int64_t kMaxClockSkewSeconds = 300;

/// The outcome of checkClock.
enum class ClockCheck {
    Ok,         ///< The clock is plausible.
    RolledBack, ///< The clock is behind what this device has already seen.
};

/// Compares the wall clock (Unix seconds) with the stored high-water mark and the issue time
/// of the token in hand. Zero for either means "not known yet".
ClockCheck checkClock(std::int64_t nowUnix, std::int64_t highWaterUnix,
                      std::int64_t tokenIssuedAtUnix) noexcept;

/// The mark to store after an Ok check: it never moves backwards.
std::int64_t advanceHighWater(std::int64_t highWaterUnix, std::int64_t nowUnix) noexcept;

} // namespace afterglow
