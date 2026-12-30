// Floating seats: taken at activation, renewed at half-life, lost and retaken, given back,
// borrowed for offline use, and two seats against three machines (M2's exit criterion).
#include "afterglow/licensing.hpp"
#include "machine.hpp"

#include <catch2/catch_test_macros.hpp>

using afterglow::decodeLicenseCache;
using afterglow::Outcome;
using S = afterglow::LicenseState;
using namespace afterglow::test;

namespace {
std::unique_ptr<Format> leased(World& w, Machine& m) {
    auto f = m.format();
    (*f)->load(w.ms);
    REQUIRE((*f)->activate("FLOAT-1", w.ms).kind == Outcome::Kind::Ok);
    REQUIRE(f->state() == S::FloatingLeased);
    return f;
}
} // namespace

TEST_CASE("floating: a seat at activation, renewed halfway through its lease", "[floating]") {
    World w;
    w.api.addLicense("FLOAT-1", true);
    auto& m = w.machine();
    auto f = leased(w, m);
    CHECK(decodeLicenseCache(*m.file->blob)->floating);
    const auto until = (*f)->claims()->leaseUntil;
    CHECK(until == w.server.nowUnixSeconds() + 900);
    w.run(*f, 7 * kMinute);
    CHECK(w.api.calls("/leases") == 0);
    w.run(*f, kMinute);
    CHECK(w.api.calls("/leases") == 1);
    CHECK((*f)->claims()->leaseUntil > until);
    w.run(*f, kHour);
    CHECK(w.api.calls("/leases") == 8); // due every 7.5 minutes: every 8th one-minute tick
    CHECK(w.api.calls("/validate") == 0);
    CHECK(f->state() == S::FloatingLeased);
}

TEST_CASE("floating: a lost lease, then the seat back", "[floating]") {
    World w;
    w.api.addLicense("FLOAT-1", true);
    auto f = leased(w, w.machine());
    w.api.down = true;
    w.run(*f, 14 * kMinute);
    CHECK(f->state() == S::FloatingLeased); // retrying, the lease still runs
    w.run(*f, kMinute);
    CHECK(f->state() == S::FloatingLeaseLost);
    CHECK_FALSE(afterglow::allowsNewSession((*f)->snapshot()));
    w.api.down = false;
    w.run(*f, 5 * kMinute);
    CHECK(f->state() == S::FloatingLeased);
}

TEST_CASE("floating: the next launch takes a new lease, or has none", "[floating]") {
    World w;
    w.api.addLicense("FLOAT-1", true);
    auto& m = w.machine();
    leased(w, m);
    w.pass(kHour); // the plugin was closed; its lease ran out
    auto f = m.format();
    (*f)->load(w.ms);
    CHECK(f->state() == S::Loading); // sessions wait for the first tick's lease
    (*f)->tick(w.ms);
    CHECK(f->state() == S::FloatingLeased);

    w.pass(kHour);
    w.api.down = true;
    auto g = m.format();
    (*g)->load(w.ms);
    const Outcome out = (*g)->tick(w.ms);
    CHECK(g->state() == S::FloatingLeaseLost);
    CHECK(out.kind == Outcome::Kind::Unreachable);
}

TEST_CASE("floating: two seats, a third machine refused until one is given back", "[floating]") {
    World w;
    auto& lic = w.api.addLicense("FLOAT-1", true);
    lic.seats = 2;
    lic.maxActivations = 3;
    auto& a = w.machine(kMachineA);
    auto& b = w.machine(kMachineB);
    auto& c = w.machine(kMachineC);
    auto fa = leased(w, a);
    auto fb = leased(w, b);
    auto fc = c.format();
    (*fc)->load(w.ms);
    const Outcome refused = (*fc)->activate("FLOAT-1", w.ms);
    CHECK(refused.code == "NO_SEATS_AVAILABLE");
    CHECK(fc->state() == S::Unlicensed);

    CHECK((*fa)->release(w.ms).kind == Outcome::Kind::Ok);
    CHECK((*fc)->activate("FLOAT-1", w.ms).kind == Outcome::Kind::Ok);
    CHECK(fc->state() == S::FloatingLeased);

    // C closes; its lease runs out. A asks for a seat again and waits for it, retrying.
    CHECK((*fa)->lease(w.ms).code == "NO_SEATS_AVAILABLE");
    CHECK(fa->state() == S::FloatingLeaseLost);
    for (int i = 0; i < 20; ++i) { // B and A keep ticking; C does not
        w.pass(kMinute);
        (*fb)->tick(w.ms);
        (*fa)->tick(w.ms);
    }
    CHECK(fa->state() == S::FloatingLeased);
    CHECK(fb->state() == S::FloatingLeased);
    CHECK(w.api.calls("/leases") < 30); // backoff, not a request per tick
}

TEST_CASE("floating: a launch with every seat taken waits for one", "[floating]") {
    World w;
    w.api.addLicense("FLOAT-1", true).seats = 1;
    auto& a = w.machine(kMachineA);
    auto& b = w.machine(kMachineB);
    leased(w, b); // B takes the only seat and closes; its lease runs out
    w.pass(kHour);
    auto fa = leased(w, a); // A takes it
    auto relaunched = b.format();
    (*relaunched)->load(w.ms);
    const Outcome out = (*relaunched)->tick(w.ms);
    CHECK(out.code == "NO_SEATS_AVAILABLE");
    CHECK(relaunched->state() == S::FloatingLeaseLost); // seat unavailable, not unlicensed
    CHECK((*fa)->release(w.ms).kind == Outcome::Kind::Ok);
    w.run(*relaunched, 2 * kMinute);
    CHECK(relaunched->state() == S::FloatingLeased);
}

TEST_CASE("floating: release gives the seat back and takes none until asked", "[floating]") {
    World w;
    w.api.addLicense("FLOAT-1", true);
    auto f = leased(w, w.machine());
    const Outcome out = (*f)->release(w.ms);
    CHECK(out.kind == Outcome::Kind::Ok);
    CHECK(f->state() == S::FloatingLeaseLost);
    CHECK_FALSE(out.transition.showNotice);
    w.run(*f, kHour);
    CHECK(w.api.calls("/leases") == 0);
    CHECK((*f)->lease(w.ms).kind == Outcome::Kind::Ok);
    CHECK(f->state() == S::FloatingLeased);
}

// Closing the host is not the customer's "Give seat back": the seat goes back to the pool,
// but neither another format still running on this computer nor the next launch waits for
// a click.
TEST_CASE("floating: closing one format frees the seat but stops no format", "[floating]") {
    World w;
    auto& lic = w.api.addLicense("FLOAT-1", true);
    lic.seats = 1;
    auto& m = w.machine();
    auto vst3 = leased(w, m);
    auto au = m.format(); // the same computer, another host: the same seat
    (*au)->load(w.ms);
    REQUIRE(au->state() == S::FloatingLeased);
    REQUIRE((*vst3)->releaseOnClose(w.ms).kind == Outcome::Kind::Ok);
    CHECK(w.api.calls("/release") == 1);
    CHECK_FALSE(decodeLicenseCache(*m.file->blob)->released);
    w.run(*au, kHour);
    CHECK(au->state() == S::FloatingLeased); // its next heartbeat took the seat again
    const int asked = w.api.calls("/leases");
    auto relaunched = m.format();
    (*relaunched)->load(w.ms);
    (*relaunched)->tick(w.ms); // on the lease in the file, whose seat may be free: it asks now
    CHECK(relaunched->state() == S::FloatingLeased);
    CHECK(w.api.calls("/leases") == asked + 1);
    // A borrowed seat is held across closing; so is one already given back.
    REQUIRE((*relaunched)->borrow(kDay, w.ms).kind == Outcome::Kind::Ok);
    CHECK((*relaunched)->releaseOnClose(w.ms).kind == Outcome::Kind::Idle);
    REQUIRE((*au)->release(w.ms).kind == Outcome::Kind::Ok);
    CHECK((*au)->releaseOnClose(w.ms).kind == Outcome::Kind::Idle);
    CHECK(w.api.calls("/release") == 2);
}

TEST_CASE("floating: a seat given back stays given back on the next launch", "[floating]") {
    World w;
    w.api.addLicense("FLOAT-1", true);
    auto& m = w.machine();
    auto f = leased(w, m);
    REQUIRE((*f)->borrow(kDay, w.ms).kind == Outcome::Kind::Ok); // a borrow, given back early
    const auto end = (*f)->claims()->leaseUntil;
    REQUIRE((*f)->release(w.ms).kind == Outcome::Kind::Ok);
    const auto file = decodeLicenseCache(*m.file->blob);
    REQUIRE(file);
    CHECK(file->released);
    CHECK(file->token.empty());        // the token still verifies: it goes from the file too
    CHECK(file->borrowedUntil == end); // the server counts it until then: every format says so
    w.api.down = true;                 // offline, as a borrow would be
    auto relaunched = m.format();
    (*relaunched)->load(w.ms);
    CHECK(relaunched->state() == S::FloatingLeaseLost);
    CHECK((*relaunched)->seatGivenBack());
    w.api.down = false;
    w.run(*relaunched, kHour);
    CHECK(w.api.calls("/leases") == 0); // none taken until asked
    CHECK((*relaunched)->lease(w.ms).kind == Outcome::Kind::Ok);
    CHECK(relaunched->state() == S::FloatingLeased);
    CHECK_FALSE(decodeLicenseCache(*m.file->blob)->released);
}

// A borrow given back early still counts on the server until its
// end. The release says when others can have the seat; until then the computer can't remove
// itself (the server refuses, BORROWED_SEAT_HELD), on this launch or the next.
TEST_CASE("floating: a borrow given back early holds its seat until its end", "[floating]") {
    World w;
    w.api.addLicense("FLOAT-1", true);
    auto& m = w.machine();
    auto f = leased(w, m);
    CHECK((*f)->borrowHeldUntil() == 0);
    REQUIRE((*f)->borrow(kDay, w.ms).kind == Outcome::Kind::Ok);
    const auto end = (*f)->claims()->leaseUntil;
    CHECK((*f)->borrowHeldUntil() == end);
    w.run(*f, kHour);
    const Outcome out = (*f)->release(w.ms);
    CHECK(out.kind == Outcome::Kind::Ok);
    CHECK(out.seatFreesAtUnix == end);
    CHECK((*f)->borrowHeldUntil() == end);
    const Outcome refused = (*f)->deactivate(w.ms);
    CHECK(refused.kind == Outcome::Kind::Refused);
    CHECK(refused.code == "BORROWED_SEAT_HELD");
    auto relaunched = m.format();
    (*relaunched)->load(w.ms);
    CHECK((*relaunched)->borrowHeldUntil() == end);
    CHECK_FALSE((*relaunched)->borrowed()); // given back: closing the host has nothing to return
    w.run(*relaunched, kDay);
    CHECK((*relaunched)->borrowHeldUntil() == 0);
    CHECK((*relaunched)->deactivate(w.ms).kind == Outcome::Kind::Ok);
}

// An ordinary lease, or a borrow within the server's margin of its end, is free at once.
TEST_CASE("floating: an ordinary seat given back is free for others now", "[floating]") {
    World w;
    w.api.addLicense("FLOAT-1", true);
    auto f = leased(w, w.machine());
    const Outcome out = (*f)->release(w.ms);
    CHECK(out.kind == Outcome::Kind::Ok);
    CHECK(out.seatFreesAtUnix == 0);
    CHECK((*f)->borrowHeldUntil() == 0);
    CHECK((*f)->lease(w.ms).kind == Outcome::Kind::Ok);
    REQUIRE((*f)->borrow(kHour, w.ms).kind == Outcome::Kind::Ok);
    w.run(*f, kHour - 10 * kMinute);
    const Outcome late = (*f)->release(w.ms);
    CHECK(late.seatFreesAtUnix == 0);
    CHECK((*f)->borrowHeldUntil() == 0);
    CHECK((*f)->deactivate(w.ms).kind == Outcome::Kind::Ok);
}

// The server signs the refusal like any answer, but it refuses the borrow, not the licence.
TEST_CASE("floating: a borrow the policy doesn't allow keeps the seat in hand", "[floating]") {
    World w;
    w.api.addLicense("FLOAT-1", true).borrowing = false;
    auto f = leased(w, w.machine());
    const auto until = (*f)->claims()->leaseUntil;
    const Outcome out = (*f)->borrow(kDay, w.ms);
    CHECK(out.kind == Outcome::Kind::Refused);
    CHECK(out.code == "BORROWING_NOT_ALLOWED");
    CHECK((*f)->claims()->valid);
    CHECK((*f)->claims()->leaseUntil == until);
    CHECK((*f)->borrowHeldUntil() == 0);
    CHECK(f->state() == S::FloatingLeased);
    w.run(*f, kHour);
    CHECK(f->state() == S::FloatingLeased);
}

TEST_CASE("floating: a seat given back whose file can't be written says so", "[floating]") {
    World w;
    w.api.addLicense("FLOAT-1", true);
    auto& m = w.machine();
    auto f = leased(w, m);
    m.file->failWrites = true; // a locked or read-only licence folder
    const Outcome out = (*f)->release(w.ms);
    CHECK(out.kind == Outcome::Kind::Failed);
    CHECK(out.code == afterglow::outcome::kNotSaved);
    CHECK((*f)->seatGivenBack()); // the server freed it: this format plays no more
    CHECK(f->state() == S::FloatingLeaseLost);
}

TEST_CASE("floating: a borrowed seat says so, on every launch, until its borrow ends",
          "[floating]") {
    World w;
    w.api.addLicense("FLOAT-1", true);
    auto& m = w.machine();
    auto f = leased(w, m);
    CHECK_FALSE((*f)->borrowed()); // an ordinary lease goes back when the host closes
    REQUIRE((*f)->borrow(kDay, w.ms).kind == Outcome::Kind::Ok);
    CHECK((*f)->borrowed());
    CHECK(decodeLicenseCache(*m.file->blob)->borrowedUntil == (*f)->claims()->leaseUntil);
    w.run(*f, kHour); // its renewals keep the borrow (the server never shortens a seat)
    CHECK((*f)->borrowed());
    auto relaunched = m.format();
    (*relaunched)->load(w.ms);
    CHECK((*relaunched)->borrowed());
    w.api.down = true;
    w.run(*relaunched, kDay, 10 * kMinute);
    CHECK_FALSE((*relaunched)->borrowed());
}

TEST_CASE("floating: a borrowed seat works offline for its length", "[floating]") {
    World w;
    w.api.addLicense("FLOAT-1", true);
    auto& m = w.machine();
    auto f = leased(w, m);
    REQUIRE((*f)->borrow(3 * kDay, w.ms).kind == Outcome::Kind::Ok);
    w.api.down = true;
    w.pass(2 * kDay);
    auto relaunched = m.format(); // offline, two days on
    (*relaunched)->load(w.ms);
    CHECK(relaunched->state() == S::FloatingLeased);
    w.run(*relaunched, kDay - kHour, 10 * kMinute);
    CHECK(relaunched->state() == S::FloatingLeased);
    w.run(*relaunched, 2 * kHour, 10 * kMinute);
    CHECK(relaunched->state() == S::FloatingLeaseLost);
}

// A borrow lasts up to 14 days, but online the plugin still asks the server daily, as a
// node-locked one validates: a revocation reaches it within a day, not halfway through the
// borrow.
TEST_CASE("floating: online, a borrowed seat still hears a revocation within a day", "[floating]") {
    World w;
    w.api.addLicense("FLOAT-1", true);
    auto f = leased(w, w.machine());
    REQUIRE((*f)->borrow(14 * kDay, w.ms).kind == Outcome::Kind::Ok);
    w.run(*f, kHour, 10 * kMinute);
    CHECK(w.api.calls("/leases") == 0); // daily, not every tick
    w.api.license((*f)->licenseId()).code = "REVOKED";
    w.run(*f, kDay, 10 * kMinute);
    CHECK(f->state() == S::Revoked);
}

// A revoked or suspended floating licence waits for the seller, as a node-locked one does: it
// asks hourly, not on the lease's few-minute retry. A network failure at that check is neither
// a new denial nor a lost seat, and a reinstatement still lands within minutes of the network's
// return. (Revoking is final on the server; a suspension is the one a seller lifts.)
TEST_CASE("floating: a denied licence asks hourly, and hears a reinstatement", "[floating]") {
    for (const char* code : {"REVOKED", "SUSPENDED"}) {
        World w;
        w.api.addLicense("FLOAT-1", true);
        auto f = leased(w, w.machine());
        auto& lic = w.api.license((*f)->licenseId());
        lic.code = code;
        w.run(*f, 8 * kMinute); // the renewal at half the lease hears it
        REQUIRE(f->state() == S::Revoked);
        const int denied = w.api.calls("/leases");
        w.run(*f, 50 * kMinute);
        CHECK(w.api.calls("/leases") == denied);
        w.api.down = true;
        w.run(*f, 15 * kMinute); // the hourly call fails
        CHECK(f->state() == S::Revoked);
        w.api.down = false;
        lic.code = "VALID"; // reinstated
        w.run(*f, 5 * kMinute);
        CHECK(f->state() == S::FloatingLeased);
    }
}

TEST_CASE("floating: a reinstatement reaches a suspended licence within the hour", "[floating]") {
    World w;
    w.api.addLicense("FLOAT-1", true);
    auto f = leased(w, w.machine());
    auto& lic = w.api.license((*f)->licenseId());
    lic.code = "SUSPENDED";
    w.run(*f, 8 * kMinute);
    REQUIRE(f->state() == S::Revoked);
    lic.code = "VALID";
    w.run(*f, kHour + kMinute);
    CHECK(f->state() == S::FloatingLeased);
}

TEST_CASE("floating: a node-locked call is not made for a floating licence", "[floating]") {
    World w;
    w.api.addLicense("FLOAT-1", true);
    w.api.addLicense("NODE-1");
    auto f = w.machine().format();
    (*f)->load(w.ms);
    CHECK((*f)->lease(w.ms).code == afterglow::outcome::kNoLicense);
    REQUIRE((*f)->activate("NODE-1", w.ms).kind == Outcome::Kind::Ok);
    CHECK((*f)->release(w.ms).code == afterglow::outcome::kNoLicense);
    CHECK((*f)->borrow(0, w.ms).code == afterglow::outcome::kNoLicense);
}

// The seller removed this computer in the console while it held a seat. Give back then has
// nothing to give back: it must not fail without a word and leave the seat showing as held.
TEST_CASE("floating: giving back a seat the server no longer knows is done", "[floating]") {
    World w;
    w.api.addLicense("FLOAT-1", true);
    auto& m = w.machine();
    auto f = leased(w, m);
    w.api.removeSeat((*f)->licenseId(), deviceIdFor(kMachineA));
    const Outcome out = (*f)->release(w.ms);
    CHECK(out.kind == Outcome::Kind::Ok);
    CHECK(out.code.empty());
    CHECK(out.seatFreesAtUnix == 0);
    CHECK(f->state() == S::FloatingLeaseLost);
    CHECK((*f)->seatGivenBack());
    CHECK(afterglow::decodeLicenseCache(*m.file->blob)->token.empty()); // no format plays on it
    w.run(*f, kHour);
    CHECK(w.api.calls("/leases") == 0); // and none is taken until asked
    // Asked, the server says what became of the activation.
    const Outcome again = (*f)->lease(w.ms);
    CHECK(again.code == "NOT_ACTIVATED");
}
