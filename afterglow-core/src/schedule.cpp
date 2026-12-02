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

/// The validation a token in hand asks for: daily while it is good, hourly after a denial.
std::int64_t validateAt(const ScheduleInput& in) noexcept {
    if (in.validatedAt == 0) {
        return 0;
    }
    const bool good = in.state == S::Licensed || in.state == S::Trial || in.state == S::GracePeriod;
    return in.validatedAt + (good ? kRefreshSeconds : kDenialRecheckSeconds);
}

/// Halfway through the lease; at once without one.
std::int64_t leaseAt(const ScheduleInput& in) noexcept {
    if (in.state != S::FloatingLeased || in.leaseUntil <= in.validatedAt) {
        return 0;
    }
    return in.validatedAt + (in.leaseUntil - in.validatedAt) / 2;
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
        const auto delay =
            in.floating ? backoff(in.failures, kLeaseRetrySeconds, kLeaseRetryMaxSeconds)
                        : backoff(in.failures, kValidateRetrySeconds, kValidateRetryMaxSeconds);
        p.atUnix = std::max(p.atUnix, in.lastFailureAt + delay);
    }
    return p;
}

} // namespace afterglow
