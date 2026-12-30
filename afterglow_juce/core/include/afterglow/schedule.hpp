/// @file schedule.hpp
/// When the SDK calls the server: a pure function of the licence state, the token in hand
/// and the recent failures. Licensing (licensing.hpp) asks it on every tick.
///
/// - A node-locked licence or a trial in good standing validates once a day
///   (kRefreshSeconds after the token's validated_at). Offline it keeps working until the
///   token's exp, the 14-day grace the server signs.
/// - After a denial (expired, revoked, not activated here) it asks again hourly
///   (kDenialRecheckSeconds, the server's denial lifetime), so a renewal or a reinstatement
///   reaches a running plugin without a restart.
/// - A floating seat is renewed halfway through its lease, and at least daily (a borrow,
///   up to 14 days, still hears a revocation within a day online); without a seat it asks now.
///   A floating licence the server denied (revoked, suspended, expired) asks hourly, as a
///   node-locked one does; only a seat taken by others (NO_SEATS_AVAILABLE) is asked for again
///   on the lease's short retry.
/// - A failed call is retried with doubling delays, validation from kValidateRetrySeconds up
///   to kValidateRetryMaxSeconds, leases from kLeaseRetrySeconds up to kLeaseRetryMaxSeconds,
///   so a thousand plugins coming back online do not all call at once on a fixed beat.
///   A server that names a longer wait (Retry-After) gets it, up to the same maximum.
///
/// Pure: no clock reads, no IO, noexcept.
#pragma once

#include "afterglow/license_state.hpp"

#include <cstdint>
#include <limits>

namespace afterglow {

constexpr std::int64_t kRefreshSeconds = std::int64_t{24} * 60 * 60;
constexpr std::int64_t kDenialRecheckSeconds = std::int64_t{60} * 60;
/// The same, while sealed content waits for a key the licence has not brought.
constexpr std::int64_t kKeyRecheckSeconds = std::int64_t{60} * 60;
constexpr std::int64_t kValidateRetrySeconds = std::int64_t{5} * 60;
constexpr std::int64_t kValidateRetryMaxSeconds = std::int64_t{60} * 60;
constexpr std::int64_t kLeaseRetrySeconds = 30;
constexpr std::int64_t kLeaseRetryMaxSeconds = std::int64_t{5} * 60;

/// "Never": no call is planned.
constexpr std::int64_t kNever = (std::numeric_limits<std::int64_t>::max)();

/// The call a plan makes.
enum class Call {
    Nothing,  ///< Nothing to ask (no licence, still loading, or a seat was given back).
    Validate, ///< POST .../validate.
    Lease,    ///< POST .../leases.
};

/// What the schedule looks at.
struct ScheduleInput {
    LicenseState state = LicenseState::Loading; ///< The snapshot's state.
    bool haveLicense = false;                   ///< A licence ID and credential are held.
    bool floating = false;                      ///< The licence is floating: lease, never validate.
    bool released = false;        ///< The floating seat was given back: take none until asked.
    bool confirmNow = false;      ///< The licence came from another process's file: ask now.
    bool keyWanted = false;       ///< Sealed content waits for a key: ask within the hour.
    std::int64_t validatedAt = 0; ///< The token in hand's validated_at; 0 when there is none.
    std::int64_t leaseUntil = 0;  ///< Its lease_until; 0 when none.
    int failures = 0;             ///< Consecutive calls without a token.
    /// When the last of them failed, Unix seconds: now less the seconds since (secondsSince()),
    /// so a clock corrected meanwhile puts no retry off.
    std::int64_t lastFailureAt = 0;
    /// How long the server asked to be left alone then (Retry-After), in seconds. Followed up to
    /// the longest wait between retries, so no answer can stop the checks. 0: it didn't say.
    std::int64_t retryAfter = 0;
};

/// The next call and when it is due (Unix seconds; kNever with Call::Nothing).
struct Plan {
    Call call = Call::Nothing;
    std::int64_t atUnix = kNever;
};

/// The next call. It is due once the wall clock reaches atUnix.
Plan plan(const ScheduleInput& input) noexcept;

} // namespace afterglow
