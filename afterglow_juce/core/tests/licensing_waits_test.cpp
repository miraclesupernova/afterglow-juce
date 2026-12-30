// What Licensing waits for (a retry, a sign-in's next poll) while the computer's clock is put
// right: a studio PC that starts hours or a year fast, and is corrected once the network is up.
#include "machine.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using afterglow::Moment;
using afterglow::Outcome;
using afterglow::secondsSince;
using S = afterglow::LicenseState;
using namespace afterglow::test;

namespace {
/// A licence activated yesterday (none with no serial), then a launch on a clock that is fast, with
/// no network yet, so its first call fails; then clock and network are put right.
std::unique_ptr<Format> launchedFast(World& w, Machine& m, const char* serial, std::int64_t fast) {
    if (serial != nullptr) {
        auto before = m.format();
        (*before)->load(w.ms);
        REQUIRE((*before)->activate(serial, w.ms).kind == Outcome::Kind::Ok);
    }
    w.pass(26 * kHour);
    m.clock.advance(fast);
    w.api.down = true;
    auto f = m.format();
    (*f)->load(w.ms);
    (*f)->tick(w.ms);
    w.pass(30);
    (*f)->tick(w.ms);
    m.clock.advance(-fast);
    w.api.down = false;
    return f;
}
} // namespace

TEST_CASE("waits: a wait counts on both clocks, and never backwards", "[clock]") {
    const Moment then{10'000, kStart};
    CHECK(secondsSince(then, {10'000, kStart}) == 0);
    CHECK(secondsSince(then, {15'999, kStart + 5}) == 5);
    CHECK(secondsSince(then, {15'000, kStart - 400 * kDay}) == 5); // the clock was put back
    CHECK(secondsSince(then, {10'000, kStart + kHour}) == kHour);  // the computer slept
    CHECK(secondsSince(then, {9'000, kStart - 1}) == 0);
}

TEST_CASE("waits: a retry owed on a fast clock isn't put off when the clock is right",
          "[licensing][clock]") {
    const std::int64_t fast = GENERATE(3 * kHour, 400 * kDay);
    World w;
    auto& m = w.machine();
    SECTION("a node-locked licence") {
        w.api.addLicense("S");
        auto f = launchedFast(w, m, "S", fast);
        CHECK((*f)->nextTickUnix() <= m.clock.nowUnixSeconds() + afterglow::kValidateRetrySeconds);
        w.run(*f, 2 * kMinute);
        CHECK(f->state() == S::Licensed);
    }
    SECTION("a floating seat") {
        w.api.addLicense("F", true);
        auto f = launchedFast(w, m, "F", fast);
        w.run(*f, 2 * kMinute);
        CHECK(f->state() == S::FloatingLeased);
    }
    SECTION("an ended licence, renewed meanwhile") {
        auto& lic = w.api.addLicense("S");
        lic.expiresAt = w.server.nowUnixSeconds() + kHour;
        auto before = m.format();
        (*before)->load(w.ms);
        REQUIRE((*before)->activate("S", w.ms).kind == Outcome::Kind::Ok);
        w.pass(2 * kHour);
        (*before)->tick(w.ms);
        REQUIRE((*before)->claims()->code == "EXPIRED");
        auto f = launchedFast(w, m, nullptr, fast);
        REQUIRE(f->state() == S::Expired);
        lic.expiresAt += 365 * kDay;
        w.run(*f, afterglow::kValidateRetrySeconds);
        CHECK(f->state() == S::Licensed);
    }
}

TEST_CASE("waits: offline, the retry still backs off, and a sleep counts", "[licensing][clock]") {
    World w;
    auto& m = w.machine();
    w.api.addLicense("S");
    auto f = m.format();
    (*f)->load(w.ms);
    REQUIRE((*f)->activate("S", w.ms).kind == Outcome::Kind::Ok);
    w.api.down = true;
    w.pass(afterglow::kRefreshSeconds);
    (*f)->tick(w.ms);
    const int calls = w.api.calls("/validate");
    CHECK((*f)->nextTickUnix() == m.clock.nowUnixSeconds() + afterglow::kValidateRetrySeconds);
    w.run(*f, afterglow::kValidateRetrySeconds - kMinute);
    CHECK(w.api.calls("/validate") == calls);
    m.clock.advance(kMinute); // asleep: the monotonic clock may have stood still
    (*f)->tick(w.ms);
    CHECK(w.api.calls("/validate") == calls + 1);
}

TEST_CASE("waits: a sign-in goes on polling, and ends in time, whatever the clock does",
          "[account][clock]") {
    World w;
    w.api.addLicense("S");
    auto& m = w.machine();
    m.clock.advance(3 * kHour);
    auto f = m.format();
    (*f)->load(w.ms);
    REQUIRE((*f)->beginAccountSignIn(w.ms).kind == Outcome::Kind::Waiting);
    const std::string code = (*f)->accountSignIn()->userCode;
    m.clock.advance(-3 * kHour); // put right while the customer is in the browser
    SECTION("approved") {
        w.run(*f, kMinute, 5);
        w.api.approveGrant(code, "S");
        w.run(*f, 10, 5);
        CHECK(f->state() == S::Licensed);
    }
    SECTION("never approved, and offline") {
        w.api.down = true;
        w.run(*f, 14 * kMinute, 5);
        CHECK((*f)->accountSignIn());
        w.run(*f, 2 * kMinute, 5);
        CHECK_FALSE((*f)->accountSignIn());
    }
}

TEST_CASE("waits: a clock put forward doesn't end a sign-in", "[account][clock]") {
    World w;
    w.api.addLicense("S");
    auto& m = w.machine();
    m.clock.advance(-3 * kHour);
    auto f = m.format();
    (*f)->load(w.ms);
    REQUIRE((*f)->beginAccountSignIn(w.ms).kind == Outcome::Kind::Waiting);
    w.api.approveGrant((*f)->accountSignIn()->userCode, "S");
    m.clock.advance(3 * kHour);
    w.run(*f, 10, 5);
    CHECK(f->state() == S::Licensed);
}
