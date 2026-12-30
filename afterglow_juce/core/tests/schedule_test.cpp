// The call plan: daily validation, hourly after a denial, leases at half-life, backoff.
#include "afterglow/schedule.hpp"

#include <catch2/catch_test_macros.hpp>

using afterglow::Call;
using afterglow::kNever;
using afterglow::plan;
using afterglow::ScheduleInput;
using S = afterglow::LicenseState;

namespace {
constexpr std::int64_t kT = 1'795'780'800;

ScheduleInput held(S state) {
    ScheduleInput in;
    in.state = state;
    in.haveLicense = true;
    in.validatedAt = kT;
    return in;
}
} // namespace

TEST_CASE("schedule: nothing to ask without a licence, or while loading", "[schedule]") {
    CHECK(plan(ScheduleInput{}).call == Call::Nothing);
    CHECK(plan(ScheduleInput{}).atUnix == kNever);
    auto in = held(S::Licensed);
    in.haveLicense = false;
    CHECK(plan(in).call == Call::Nothing);
    CHECK(plan(held(S::Loading)).call == Call::Nothing);
}

TEST_CASE("schedule: validation is daily in good standing, hourly after a denial", "[schedule]") {
    for (const S s : {S::Licensed, S::Trial, S::GracePeriod}) {
        const auto p = plan(held(s));
        CHECK(p.call == Call::Validate);
        CHECK(p.atUnix == kT + afterglow::kRefreshSeconds);
    }
    for (const S s : {S::Unlicensed, S::Expired, S::Revoked}) {
        CHECK(plan(held(s)).atUnix == kT + afterglow::kDenialRecheckSeconds);
    }
    auto none = held(S::Expired); // no token in hand (it did not verify): ask now
    none.validatedAt = 0;
    CHECK(plan(none).atUnix == 0);
    auto adopted = held(S::Licensed);
    adopted.confirmNow = true;
    CHECK(plan(adopted).atUnix == 0);
}

TEST_CASE("schedule: content that waits for a key asks hourly", "[schedule]") {
    auto in = held(S::Licensed);
    in.keyWanted = true;
    CHECK(plan(in).atUnix == kT + afterglow::kKeyRecheckSeconds);
    in.failures = 10; // no answer: it waits longer, as any call does
    in.lastFailureAt = kT + 60;
    CHECK(plan(in).atUnix > kT + afterglow::kKeyRecheckSeconds);
    auto trial = held(S::Trial); // the seller may keep keys from trials: nothing to hurry for
    trial.keyWanted = true;
    CHECK(plan(trial).atUnix == kT + afterglow::kRefreshSeconds);
    auto borrowed = held(S::FloatingLeased);
    borrowed.floating = borrowed.keyWanted = true;
    borrowed.leaseUntil = kT + 14 * afterglow::kRefreshSeconds;
    CHECK(plan(borrowed).atUnix == kT + afterglow::kKeyRecheckSeconds);
}

TEST_CASE("schedule: a floating seat renews halfway, and at once without one", "[schedule]") {
    auto in = held(S::FloatingLeased);
    in.floating = true;
    in.leaseUntil = kT + 900;
    CHECK(plan(in).call == Call::Lease);
    CHECK(plan(in).atUnix == kT + 450);
    in.leaseUntil = kT + 14 * afterglow::kRefreshSeconds; // a borrow: daily, not after a week
    CHECK(plan(in).atUnix == kT + afterglow::kRefreshSeconds);
    for (const S s : {S::FloatingLeaseLost, S::Loading}) {
        in.state = s;
        CHECK(plan(in).call == Call::Lease);
        CHECK(plan(in).atUnix == 0);
    }
    in.released = true;
    CHECK(plan(in).call == Call::Nothing);
}

// A denial no seat can lift waits for the seller, as a node-locked one does; a network failure
// at the hourly check retries on the lease's short delays, so a reinstatement is not missed.
TEST_CASE("schedule: a denied floating licence asks hourly", "[schedule]") {
    for (const S s : {S::Revoked, S::Expired}) {
        auto in = held(s);
        in.floating = true;
        in.failures = 1; // the denial itself counts as a call without a seat
        in.lastFailureAt = kT;
        CHECK(plan(in).call == Call::Lease);
        CHECK(plan(in).atUnix == kT + afterglow::kDenialRecheckSeconds);
        in.failures = 2; // then the hourly call did not get through
        in.lastFailureAt = kT + afterglow::kDenialRecheckSeconds;
        CHECK(plan(in).atUnix == kT + afterglow::kDenialRecheckSeconds + 60);
    }
    auto none = held(S::Revoked); // no token in hand: ask now
    none.floating = true;
    none.validatedAt = 0;
    CHECK(plan(none).atUnix == 0);
}

TEST_CASE("schedule: failures back off, doubling to a cap", "[schedule]") {
    auto in = held(S::GracePeriod);
    in.validatedAt = kT - 2 * afterglow::kRefreshSeconds; // long overdue
    const std::int64_t failedAt = kT + 1000;
    in.lastFailureAt = failedAt;
    const std::int64_t want[] = {300, 600, 1200, 2400, 3600, 3600, 3600};
    for (int f = 1; f <= 7; ++f) {
        in.failures = f;
        CHECK(plan(in).atUnix == failedAt + want[f - 1]);
    }
    in.floating = true;
    in.state = S::FloatingLeaseLost;
    const std::int64_t lease[] = {30, 60, 120, 240, 300, 300};
    for (int f = 1; f <= 6; ++f) {
        in.failures = f;
        CHECK(plan(in).atUnix == failedAt + lease[f - 1]);
    }
    in.failures = 1'000'000; // no overflow on a long outage
    CHECK(plan(in).atUnix == failedAt + 300);
    auto due = held(S::Licensed); // a later base time wins over the retry
    due.failures = 1;
    due.lastFailureAt = kT;
    CHECK(plan(due).atUnix == kT + afterglow::kRefreshSeconds);
}

// A busy server's Retry-After is heeded as far as the SDK's own longest wait, so nothing a server
// or something in between says can keep a plugin from asking for a week.
TEST_CASE("schedule: a server may ask for a longer wait, within the usual cap", "[schedule]") {
    for (const bool floating : {false, true}) {
        INFO("floating " << floating);
        const auto most =
            floating ? afterglow::kLeaseRetryMaxSeconds : afterglow::kValidateRetryMaxSeconds;
        auto in = held(S::Licensed);
        in.floating = floating;
        in.validatedAt = kT - 30 * afterglow::kRefreshSeconds;
        in.failures = 1;
        in.lastFailureAt = kT;
        const auto usual = plan(in).atUnix;
        in.retryAfter = 1; // shorter than the backoff: the backoff stands
        CHECK(plan(in).atUnix == usual);
        in.retryAfter = most - 1;
        CHECK(plan(in).atUnix == kT + most - 1);
        in.retryAfter = 7 * afterglow::kRefreshSeconds;
        CHECK(plan(in).atUnix == kT + most);
        in.failures = 0; // answered since: over
        CHECK(plan(in).atUnix < kT);
    }
}
