/// @file schedule.cpp
/// The call plan: a base time from the token, pushed back by the retry delay.
#include "afterglow/schedule.hpp"

#include <algorithm>

namespace afterglow {
namespace {

using S = LicenseState;

/// first, doubled per extra failure, capped at most.
std::int64_t backoff(int failures, std::int64_t first, std::int64_t most) noexcept {
    std::int64_t delay = first;
    for (int i = 1; i < failures && delay < most; ++i) {
        delay *= 2;
    }
    return std::min(delay, most);
}

/// How long good standing goes without asking. A key made since the last answer would leave
/// the seller's content shut for a day, so what waits for one shortens it.
std::int64_t refreshAfter(const ScheduleInput& in) noexcept {
    return in.keyWanted && in.state != S::Trial ? kKeyRecheckSeconds : kRefreshSeconds;
}

/// The validation a token in hand asks for: daily while it is good, hourly after a denial.
std::int64_t validateAt(const ScheduleInput& in) noexcept {
    if (in.validatedAt == 0) {
        return 0;
    }
    const bool good = in.state == S::Licensed || in.state == S::Trial || in.state == S::GracePeriod;
    return in.validatedAt + (good ? refreshAfter(in) : kDenialRecheckSeconds);
}

/// Halfway through the lease, and at least daily (a borrow lasts up to 14 days, and online it
/// must hear a revocation as soon as a node-locked plugin would); at once without one. After
/// the server denied the licence, hourly: no seat frees it, only the seller.
std::int64_t leaseAt(const ScheduleInput& in) noexcept {
    if (in.state == S::Revoked || in.state == S::Expired) {
        return in.validatedAt == 0 ? 0 : in.validatedAt + kDenialRecheckSeconds;
    }
    if (in.state != S::FloatingLeased || in.leaseUntil <= in.validatedAt) {
        return 0;
    }
    return in.validatedAt + std::min((in.leaseUntil - in.validatedAt) / 2, refreshAfter(in));
}

} // namespace

Plan plan(const ScheduleInput& in) noexcept {
    if (in.state == S::Loading && !in.floating) {
        return {};
    }
    if (!in.haveLicense || (in.floating && in.released)) {
        return {};
    }
    Plan p;
    p.call = in.floating ? Call::Lease : Call::Validate;
    p.atUnix = in.confirmNow ? 0 : (in.floating ? leaseAt(in) : validateAt(in));
    if (in.failures > 0) {
        const auto first = in.floating ? kLeaseRetrySeconds : kValidateRetrySeconds;
        const auto most = in.floating ? kLeaseRetryMaxSeconds : kValidateRetryMaxSeconds;
        const auto delay =
            std::max(backoff(in.failures, first, most), std::min(in.retryAfter, most));
        p.atUnix = std::max(p.atUnix, in.lastFailureAt + delay);
    }
    return p;
}

} // namespace afterglow
