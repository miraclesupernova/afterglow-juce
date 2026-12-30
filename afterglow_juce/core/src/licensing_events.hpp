/// @file licensing_events.hpp
/// What a token means for the state machine. Internal to afterglow-core.
#pragma once

#include "afterglow/api_client.hpp"
#include "afterglow/license_state.hpp"
#include "afterglow/outcome.hpp"
#include "afterglow/token.hpp"

#include <cstdint>
#include <optional>

namespace afterglow::detail {

/// A token that grants: valid, with the code that says so.
bool isValid(const Claims& claims) noexcept;

/// The event a token brings. newSeat marks an activation's or a trial's valid answer
/// (Activated, not Validated); their denials say nothing about the licence in hand, so the
/// caller applies none. A code this SDK does not know is a denial (the API adds codes).
Event eventFor(const Claims& claims, bool newSeat, bool fresh, std::int64_t nowMs) noexcept;

/// A denial that says only that this device holds no seat: a trial in use plays on (trial.hpp).
bool leavesTrial(const Claims& claims) noexcept;

/// An answer without a token, as an Outcome.
void describe(const Answer& answer, Outcome& out);

/// Whether a is a later word of the server about one seat than b. Two leases of one second: the
/// longer, since a renewal never shortens a borrow.
bool later(const Claims& a, const Claims& b) noexcept;

/// How old a stored answer must be before a load asks again whether the licence was renewed.
/// A session opens many instances in several formats at once, and a host's scan loads them
/// again: within this, the first instance's answer, shared through the licence file, stands for
/// all of them instead of each asking the server.
constexpr std::int64_t kRenewalRecheckSeconds = 10 * 60;

/// Whether a stored token's licence may have been renewed since the server signed it: an
/// EXPIRED answer, or a subscription in its grace, past what it paid for (paid_through is absent
/// once owned), answered at least kRenewalRecheckSeconds ago. Read at load, the server is asked
/// at the first tick instead of at the hourly recheck or the daily check, so a renewal made while
/// the plugin was closed works at its next launch. Another denial (revoked, suspended) is the
/// seller's to lift: it waits its hour.
inline bool mayBeRenewed(const Claims& c, std::int64_t serverNow) noexcept {
    if (serverNow - c.validatedAt < kRenewalRecheckSeconds) {
        return false; // just answered: a renewal since then is what Check now is for
    }
    if (!isValid(c)) {
        return c.code == "EXPIRED";
    }
    return c.paidThrough != 0 && c.paidThrough <= serverNow; // only a subscription's has one
}

/// The token iat the clock guard compares with: none for an offline file's token, whose
/// machine's clock may sit a day off the server's (kMaxOfflineClockSkewSeconds).
inline std::int64_t guardedIat(const std::optional<Claims>& claims) noexcept {
    return claims && !claims->offline ? claims->iat : 0;
}

} // namespace afterglow::detail
