// A licence renewed while the plugin was closed: an expired one, or a subscription past what it
// paid for, asks the server at the next launch's first tick, so the renewal works at once.
#include "afterglow/licensing.hpp"
#include "machine.hpp"

#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <vector>

using afterglow::Outcome;
using S = afterglow::LicenseState;
using namespace afterglow::test;

namespace {
afterglow::test::FakeLicense& subscription(World& w, std::int64_t paidFor) {
    auto& lic = w.api.addLicense("SERIAL-1");
    lic.subscription = true;
    lic.paidThrough = w.server.nowUnixSeconds() + paidFor;
    lic.expiresAt = lic.paidThrough + 7 * kDay; // the grace
    return lic;
}

std::unique_ptr<Format> activated(World& w, Machine& m) {
    auto f = m.format();
    (*f)->load(w.ms);
    REQUIRE((*f)->activate("SERIAL-1", w.ms).kind == Outcome::Kind::Ok);
    return f;
}
} // namespace

TEST_CASE("renewal: the token says what the subscription paid for", "[licensing]") {
    World w;
    auto& lic = subscription(w, 30 * kDay);
    auto f = activated(w, w.machine());
    REQUIRE((*f)->claims());
    CHECK((*f)->claims()->subscription);
    CHECK((*f)->claims()->paidThrough == lic.paidThrough);
    CHECK_FALSE((*f)->claims()->owned);
    lic.owned = true; // rent-to-own's last payment
    (*f)->check(w.ms);
    CHECK((*f)->claims()->owned);
    CHECK((*f)->claims()->paidThrough == 0);
}

TEST_CASE("renewal: an expired licence renewed while closed works at the next launch",
          "[licensing]") {
    World w;
    auto& lic = w.api.addLicense("SERIAL-1"); // a yearly licence, not a subscription
    lic.expiresAt = w.server.nowUnixSeconds() + kDay;
    auto& m = w.machine();
    auto f = activated(w, m);
    w.run(*f, 2 * kDay, 10 * kMinute); // ended, and the server said EXPIRED
    REQUIRE(f->state() == S::Expired);
    REQUIRE((*f)->claims());
    REQUIRE((*f)->claims()->code == "EXPIRED");
    CHECK_FALSE((*f)->claims()->subscription);
    f.reset(); // the plugin is closed

    lic.expiresAt += 365 * kDay; // renewed
    w.pass(10 * kMinute);
    auto next = m.format();
    (*next)->load(w.ms);
    CHECK(next->state() == S::Expired);
    const int before = w.api.calls("/validate");
    (*next)->tick(w.ms);
    CHECK(w.api.calls("/validate") == before + 1); // not an hour later
    CHECK(next->state() == S::Licensed);
}

TEST_CASE("renewal: a lapsed subscription says so, and a revocation waits its hour",
          "[licensing]") {
    World w;
    auto& lic = subscription(w, kDay);
    auto& m = w.machine();
    auto f = activated(w, m);
    w.run(*f, 9 * kDay, 10 * kMinute);
    REQUIRE(f->state() == S::Expired);
    CHECK((*f)->claims()->subscription); // the denial says it was a subscription
    CHECK((*f)->claims()->paidThrough == lic.paidThrough);
    lic.code = "REVOKED";
    lic.expiresAt += 30 * kDay;
    (*f)->check(w.ms);
    REQUIRE(f->state() == S::Revoked);
    f.reset();
    auto next = m.format(); // no renewal can lift a revocation: the hourly recheck will do
    (*next)->load(w.ms);
    const int before = w.api.calls("/validate");
    (*next)->tick(w.ms);
    CHECK(w.api.calls("/validate") == before);
}

TEST_CASE("renewal: offline, the launch's ask backs off as any failed call", "[licensing]") {
    World w;
    subscription(w, kDay);
    auto& m = w.machine();
    auto f = activated(w, m);
    w.run(*f, 9 * kDay, 10 * kMinute);
    REQUIRE(f->state() == S::Expired);
    f.reset();
    w.pass(10 * kMinute); // past the answer's ten minutes
    w.api.down = true;
    auto next = m.format();
    (*next)->load(w.ms);
    const int before = w.api.calls("/validate");
    w.run(*next, 4 * kMinute, kMinute);
    CHECK(w.api.calls("/validate") == before + 1); // once, then the backoff's five minutes
    CHECK(next->state() == S::Expired);
    CHECK((*next)->nextTickUnix() >= w.server.nowUnixSeconds() + kMinute);
}

TEST_CASE("renewal: a subscription in its grace asks at launch; a paid one does not",
          "[licensing]") {
    World w;
    auto& lic = subscription(w, kHour);
    auto& m = w.machine();
    activated(w, m);
    w.pass(2 * kHour); // past what was paid, closed; renewed meanwhile
    lic.paidThrough += 30 * kDay;
    lic.expiresAt += 30 * kDay;
    auto next = m.format();
    (*next)->load(w.ms);
    CHECK(next->state() == S::Licensed); // the grace: it plays
    const int before = w.api.calls("/validate");
    (*next)->tick(w.ms);
    CHECK(w.api.calls("/validate") == before + 1);
    CHECK((*next)->claims()->paidThrough == lic.paidThrough);

    auto paid = m.format(); // paid through a month on: the daily check is soon enough
    (*paid)->load(w.ms);
    (*paid)->tick(w.ms);
    CHECK(w.api.calls("/validate") == before + 1);
}

TEST_CASE("renewal: instances loading within ten minutes of an answer share it", "[licensing]") {
    World w;
    subscription(w, kHour);
    auto& m = w.machine();
    activated(w, m);
    w.pass(2 * kHour); // in the grace, closed; not renewed
    const int before = w.api.calls("/validate");
    auto first = m.format();
    (*first)->load(w.ms);
    (*first)->tick(w.ms);
    REQUIRE(w.api.calls("/validate") == before + 1); // the session's first instance asks
    std::vector<std::unique_ptr<Format>> more;
    for (int i = 0; i < 5; ++i) { // the rest of the session, and a host's scan
        w.pass(kMinute);
        more.push_back(m.format());
        (*more.back())->load(w.ms);
        (*more.back())->tick(w.ms);
        CHECK(more.back()->state() == S::Licensed);
    }
    CHECK(w.api.calls("/validate") == before + 1); // its answer stood for all of them
    w.pass(10 * kMinute);
    auto later = m.format(); // the next launch, ten minutes on, asks again
    (*later)->load(w.ms);
    (*later)->tick(w.ms);
    CHECK(w.api.calls("/validate") == before + 2);
}

// Reinstated while others hold every seat: the licence is good, so the plugin waits for a seat
// on the lease's short retry and says so, not "suspended" until the next hourly check.
TEST_CASE("renewal: a denied floating licence that is good again waits for a seat", "[licensing]") {
    World w;
    auto& lic = w.api.addLicense("SERIAL-1", true);
    lic.seats = 1;
    auto f = activated(w, w.machine());
    lic.code = "SUSPENDED";
    (*f)->check(w.ms);
    REQUIRE(f->state() == S::Revoked);
    w.pass(kHour);
    lic.code = "VALID";
    auto other = activated(w, w.machine(kMachineB));
    const Outcome out = (*f)->check(w.ms);
    CHECK(out.code == "NO_SEATS_AVAILABLE");
    CHECK(f->state() == S::FloatingLeaseLost);
    REQUIRE((*other)->release(w.ms).kind == Outcome::Kind::Ok);
    w.run(*f, 5 * kMinute);
    CHECK(f->state() == S::FloatingLeased);
}
