/// @file clock_guard.hpp
/// Detects a clock set back, slowed or stopped to stretch an offline licence, a trial or a
/// grace period.
///
/// Offline decisions (expiry, grace, trial end) run on the local wall clock, which a user can
/// fake for one process (RunAsDate, libfaketime) behind a firewall. The guard keeps a
/// high-water mark: the latest time this device is known to have reached, stored in the
/// licence file. A clock earlier than the mark, or earlier than the issue time of the token in
/// hand, by more than kMaxClockSkewSeconds is a rollback: the controller applies
/// ClockRolledBack, which ends offline trust until a fresh server reply.
///
/// Three things move the mark forward, each a floor on what the time can honestly be:
/// - The wall clock itself, on every check (advanceHighWater).
/// - The monotonic clock (paceFloor): while the plugin runs, the wall clock must keep pace with
///   it. A wall clock that falls behind it by more than kMaxClockSkewSeconds plus
///   1/kPaceAllowanceDivisor of the time elapsed is stopped, slowed or set back; the mark then
///   carries the monotonic time, and is saved, so the next launch on the same clock is caught
///   before any audio plays. A wall clock that runs ahead of it (the computer slept, the clock
///   was set forward) only moves the reference on: sleep never counts against anyone.
/// - The file system's stamp on the licence file (Storage::changedAtUnix), set by the
///   operating system's clock, not this process's: a clock behind the stamp of a file already
///   written by more than kMaxStampSkewSeconds is behind the system's own. It counts only until
///   the server answers in this process: from then the measured skew corrects the clock.
///
/// The controller:
/// - on every check and every save, stores advanceHighWater(mark, now) when checkClock is Ok;
/// - on a fresh server token, stores the token's iat (server time) as the new mark, so a clock
///   that once ran fast and was corrected does not count as a rollback forever.
///
/// A clock that is steadily behind was never set back: the server's answer measures by how much,
/// the licence file keeps it, and a launch offline whose clock alone is behind the mark adds it
/// back first (Licensing). The time so corrected must still reach the mark.
///
/// What it cannot catch (no client-side guard can; the server's answers, which every token's
/// end forces, are the real limit):
/// - A clock faked from the first launch on and never shown the real time. The licence then
///   runs as long as the plugin is open on the fake clock (it cannot start in the past of a
///   token's issue time).
/// - Time the plugin is closed, when a tool fakes the file system's stamps too (libfaketime
///   does by default) or the platform gives none (Windows), and sets the clock to the latest
///   mark at every launch: each session then spends licence time only while it runs.
/// - A tool that also fakes the monotonic clock: the pace check then sees the clocks agree.
/// - A clock that ran fast and was then put right offline is indistinguishable from one set
///   back: such a computer needs one connection, as before.
///
/// Pure: no clock reads, no IO, noexcept.
#pragma once

#include <cstdint>

namespace afterglow {

/// Allowed difference between client and server clocks. Equals the server's own allowance;
/// the shared token vectors pin both (max_clock_skew_seconds).
constexpr std::int64_t kMaxClockSkewSeconds = 300;

/// How far the licence file's stamp may be ahead of this clock before it counts against it:
/// a licence folder on a network share is stamped by the file server's clock.
constexpr std::int64_t kMaxStampSkewSeconds = 2 * 60 * 60;

/// The most a clock may have been behind the server's for the licence file to say so
/// (license_cache.hpp, Clock-Behind). A clock further out asks for one connection.
constexpr std::int64_t kMaxSavedClockBehindSeconds = 24 * 60 * 60;

/// The wall clock may lose 1/kPaceAllowanceDivisor of the monotonic time elapsed (1%) without
/// counting against it: time sync slews a clock by far less (at most 0.05%).
constexpr std::int64_t kPaceAllowanceDivisor = 100;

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

/// The wall clock's pace against one process's monotonic clock.
struct ClockPace {
    bool anchored = false;     ///< false until the first reading, and after reset().
    std::int64_t wallAt = 0;   ///< The wall clock at the reference, Unix seconds.
    std::int64_t monoAtMs = 0; ///< The monotonic clock at the reference, milliseconds.
    /// Forgets the reference: the next reading starts a new one.
    void reset() noexcept { anchored = false; }
};

/// Takes one reading of both clocks and returns the earliest time the wall clock can honestly
/// show now: the wall clock at the reference plus the monotonic time since, less the
/// allowance (kPaceAllowanceDivisor). 0 while there is no reference yet. A wall clock at or
/// ahead of where the monotonic clock puts it becomes the new reference, as does a monotonic
/// clock that went backwards (a counter restarted), so the floor is never ahead of an honest
/// clock by more than its rounding.
std::int64_t paceFloor(ClockPace& pace, std::int64_t wallUnix, std::int64_t monoMs) noexcept;

/// A moment on both of this machine's clocks: what a wait is counted from.
struct Moment {
    std::int64_t monoMs = 0;   ///< The monotonic clock, milliseconds.
    std::int64_t wallUnix = 0; ///< The wall clock, Unix seconds.
};

/// Whole seconds from then to now, by whichever clock counted more; never negative. The wall
/// clock alone would make a wait begun on a fast clock last until the clock, once corrected,
/// gets there again: hours, or a year. The monotonic one alone may stop while the computer
/// sleeps. A wait can so only end early (a clock set forward), never late.
std::int64_t secondsSince(const Moment& then, const Moment& now) noexcept;

} // namespace afterglow
