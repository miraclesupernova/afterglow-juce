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
