// Two formats of one plugin on one computer, whose requests, saves and clocks cross: what one
// writes between another's read and its own write must cost the customer nothing.
#include "crossing.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using afterglow::decodeLicenseCache;
using afterglow::LicenseCache;
using afterglow::Outcome;
using S = afterglow::LicenseState;
using namespace afterglow::test;

TEST_CASE("crossing: a borrow right after another format gave the seat back", "[crossing]") {
    Pair t(true);
    REQUIRE((*t.b)->release(t.w.ms).kind == Outcome::Kind::Ok);
    t.w.pass(20);
    REQUIRE(t.a->state() == S::FloatingLeased); // a has not ticked yet
    const auto out = (*t.a)->borrow(7 * kDay, t.w.ms);
    REQUIRE(out.kind == Outcome::Kind::Ok);
    CHECK_FALSE(t.file().released);
    CHECK_FALSE(t.file().token.empty());
    t.w.pass(40);
    t.w.api.down = true;
    (*t.a)->tick(t.w.ms);
    CHECK(t.a->state() == S::FloatingLeased);
    CHECK((*t.a)->borrowed());
    CHECK(t.relaunch()->state() == S::FloatingLeased);
}

TEST_CASE("crossing: giving a seat back keeps the borrow another format took", "[crossing]") {
    Pair t(true);
    REQUIRE((*t.b)->borrow(7 * kDay, t.w.ms).kind == Outcome::Kind::Ok);
    t.w.pass(20);
    const auto out = (*t.a)->release(t.w.ms);
    REQUIRE(out.kind == Outcome::Kind::Ok);
    CHECK(out.seatFreesAtUnix != 0);
    CHECK(t.file().borrowedUntil != 0);
    t.tickAll();
    CHECK((*t.a)->borrowHeldUntil() != 0);
    const auto d = (*t.a)->deactivate(t.w.ms);
    CHECK(d.code == "BORROWED_SEAT_HELD");
}

TEST_CASE("crossing: giving back a seat another format activated again", "[crossing]") {
    Pair t(true);
    REQUIRE((*t.b)->activate("S", t.w.ms).kind == Outcome::Kind::Ok);
    t.w.pass(20);
    const auto out = (*t.a)->release(t.w.ms);
    CHECK(out.kind == Outcome::Kind::Ok);
    CHECK(out.code == "");
    (*t.a)->tick(t.w.ms);
    CHECK((*t.a)->seatGivenBack());
}

TEST_CASE("crossing: an activation not saved outlives the old seat's routine save", "[crossing]") {
    Pair t;
    t.w.api.addLicense("NEW");
    const auto old = (*t.a)->licenseId();
    // a can read the folder but not write (its host's sandbox); b can.
    t.m.file->failWrites = true;
    REQUIRE((*t.a)->activate("NEW", t.w.ms).code == afterglow::outcome::kNotSaved);
    const auto mine = (*t.a)->licenseId();
    REQUIRE(mine != old);
    t.m.file->failWrites = false;
    t.w.pass(61 * kMinute);
    SECTION("b saves its clock mark") {
        (*t.b)->tick(t.w.ms);
    }
    SECTION("a makes an offline request itself") {
        (*t.a)->offlineRequest(t.w.ms);
    }
    (*t.a)->tick(t.w.ms);
    CHECK((*t.a)->licenseId() == mine);
    (*t.b)->tick(t.w.ms);
    CHECK((*t.b)->licenseId() == mine);
}

TEST_CASE("crossing: an activation not saved outlives a format opened meanwhile", "[crossing]") {
    Pair t;
    t.w.api.addLicense("NEW");
    if (GENERATE(true, false))
        t.m.file->failWrites = true;
    else
        t.m.lock.available = false;
    REQUIRE((*t.a)->activate("NEW", t.w.ms).code == afterglow::outcome::kNotSaved);
    const auto mine = (*t.a)->licenseId();
    t.m.file->failWrites = false;
    t.m.lock.available = true; // free again a moment later
    t.w.pass(10);
    auto c = t.relaunch(); // a format opened now: load() and its first tick
    t.w.pass(20);
    (*t.a)->tick(t.w.ms);
    CHECK((*t.a)->licenseId() == mine);
    CHECK(t.file().licenseId == mine);
}

TEST_CASE("crossing: a floating licence activated again outlives the old credential's denial",
          "[crossing]") {
    Pair t(true);
    t.m.file->failWrites = true;
    REQUIRE((*t.a)->activate("S", t.w.ms).code == afterglow::outcome::kNotSaved);
    t.m.file->failWrites = false;
    t.w.pass(8 * kMinute);
    (*t.b)->tick(t.w.ms); // heartbeat: NOT_ACTIVATED for the replaced credential
    (*t.a)->tick(t.w.ms);
    (*t.b)->tick(t.w.ms);
    CHECK(t.a->state() == S::FloatingLeased);
    CHECK(t.b->state() == S::FloatingLeased);
}

TEST_CASE("crossing: a borrow not saved outlives another format's older save", "[crossing]") {
    Pair t(true);
    // b is about to save its mark: the lock is busy with it when a borrows.
    t.m.lock.available = false;
    const auto out = (*t.a)->borrow(7 * kDay, t.w.ms);
    REQUIRE(out.kind == Outcome::Kind::Ok);
    CHECK(out.code == afterglow::outcome::kNotSaved); // said: a launch offline would find no seat
    REQUIRE((*t.a)->unsaved());
    t.m.lock.available = true;
    { // b's write that held the lock lands now: its own word, older than the borrow
        auto f = t.file();
        f.highWater += 60;
        t.m.file->blob = *afterglow::encodeLicenseCache(f);
    }
    t.w.pass(kMinute);
    (*t.a)->tick(t.w.ms);
    CHECK(t.file().borrowedUntil != 0);
    (*t.a)->releaseOnClose(t.w.ms);
    t.w.api.down = true;
    t.w.pass(kDay);
    CHECK(t.relaunch()->state() == S::FloatingLeased);
}

TEST_CASE("crossing: a borrow not saved outlives a format opened meanwhile", "[crossing]") {
    Pair t(true);
    t.w.pass(kMinute);
    t.m.file->failWrites = true;
    REQUIRE((*t.a)->borrow(7 * kDay, t.w.ms).kind == Outcome::Kind::Ok);
    REQUIRE((*t.a)->unsaved());
    t.m.file->failWrites = false;
    t.w.pass(10);
    auto c = t.relaunch();
    t.w.pass(20);
    (*t.a)->tick(t.w.ms);
    CHECK_FALSE((*t.a)->unsaved());
    CHECK(t.file().borrowedUntil != 0);
    (*t.a)->releaseOnClose(t.w.ms);
    t.w.api.down = true;
    t.w.pass(kDay);
    CHECK(t.relaunch()->state() == S::FloatingLeased);
}

TEST_CASE("crossing: a late save gives way to an activation written while it waited",
          "[crossing]") {
    Pair t;
    t.w.api.addLicense("NEW");
    t.w.api.addLicense("NEWER");
    HookLock lock;
    MemoryStorage st(t.m.file);
    FakeFingerprint fp(t.m.machineId);
    CountingEntropy en;
    afterglow::Licensing l(t.w.api.config(), {t.w.api, st, lock, t.m.clock, fp, en});
    l.load(t.w.ms);
    t.m.file->failWrites = true;
    REQUIRE(l.activate("NEW", t.w.ms).code == afterglow::outcome::kNotSaved);
    t.m.file->failWrites = false;
    t.w.pass(kMinute);
    lock.onAcquire = [&] { REQUIRE((*t.b)->activate("NEWER", t.w.ms).code == "VALID"); };
    l.tick(t.w.ms);
    const auto newer = (*t.b)->licenseId();
    CHECK(t.file().licenseId == newer);
    (*t.b)->tick(t.w.ms);
    CHECK((*t.b)->licenseId() == newer);
}

TEST_CASE("crossing: a seat given back while a borrow is on its way", "[crossing]") {
    Pair t(true);
    HookLock lock;
    MemoryStorage storage(t.m.file);
    FakeFingerprint machine(t.m.machineId);
    CountingEntropy entropy;
    afterglow::Licensing l(t.w.api.config(), {t.w.api, storage, lock, t.m.clock, machine, entropy});
    l.load(t.w.ms);
    l.tick(t.w.ms);
    // The file says "given back" by the time the granted borrow is to be written.
    lock.onAcquire = [&] {
        auto f = t.file();
        f.released = true;
        f.token.clear();
        t.m.file->blob = *afterglow::encodeLicenseCache(f);
    };
    REQUIRE(l.borrow(7 * kDay, t.w.ms).code == "VALID");
    CHECK_FALSE(t.file().released);
    CHECK(t.file().borrowedUntil != 0);
    CHECK_FALSE(t.file().token.empty());
}

TEST_CASE("crossing: a give-back not saved undoes no seat taken since", "[crossing]") {
    Pair t(true);
    t.m.file->failWrites = true;
    REQUIRE((*t.a)->release(t.w.ms).code == afterglow::outcome::kNotSaved);
    t.m.file->failWrites = false;
    t.w.pass(10);
    REQUIRE((*t.b)->borrow(7 * kDay, t.w.ms).kind == Outcome::Kind::Ok);
    (*t.a)->tick(t.w.ms);
    CHECK_FALSE(t.file().released);
    CHECK(t.file().borrowedUntil != 0);
}

TEST_CASE("crossing: an owed seat never replaces a newer SDK's activation", "[crossing]") {
    Pair t;
    t.w.api.addLicense("NEW");
    t.m.file->failWrites = true;
    REQUIRE((*t.a)->activate("NEW", t.w.ms).code == afterglow::outcome::kNotSaved);
    t.m.file->failWrites = false;
    auto& blob = *t.m.file->blob; // a newer SDK activates another licence
    blob.replace(blob.find("Version: 1"), 10, "Version: 2");
    const auto theirs = blob;
    t.w.pass(kMinute);
    (*t.a)->tick(t.w.ms);
    CHECK((*t.m.file->blob == theirs));
}

TEST_CASE("crossing: a borrow over an activation never saved says so", "[crossing]") {
    World w;
    auto& m = w.machine();
    w.api.addLicense("S", true);
    auto a = m.format();
    (*a)->load(w.ms);
    m.file->failWrites = true;
    REQUIRE((*a)->activate("S", w.ms).code == afterglow::outcome::kNotSaved);
    const auto out = (*a)->borrow(7 * kDay, w.ms);
    CHECK(out.kind == Outcome::Kind::Ok);
    CHECK((*a)->unsaved());
    CHECK(out.code == afterglow::outcome::kNotSaved);
}

TEST_CASE("crossing: a borrow not saved outlives the give-back it crossed", "[crossing]") {
    Pair t(true);
    HookLock lock;
    MemoryStorage st(t.m.file);
    FakeFingerprint fp(t.m.machineId);
    CountingEntropy en;
    // the release lands while the borrow is on its way: before the server hears of it
    HookNet net(t.w);
    afterglow::Licensing l(t.w.api.config(), {net, st, lock, t.m.clock, fp, en});
    l.load(t.w.ms);
    l.tick(t.w.ms);
    t.w.pass(20);
    net.before = [&] {
        REQUIRE((*t.b)->release(t.w.ms).kind == Outcome::Kind::Ok);
        t.m.file->failWrites = true;
    };
    const auto out = l.borrow(7 * kDay, t.w.ms);
    REQUIRE(out.kind == Outcome::Kind::Ok);
    REQUIRE(out.code == afterglow::outcome::kNotSaved);
    t.m.file->failWrites = false;
    t.w.pass(kMinute);
    l.tick(t.w.ms);
    t.w.pass(kMinute);
    l.tick(t.w.ms);
    CHECK_FALSE(t.file().released);
    CHECK(l.snapshot().state == S::FloatingLeased);
    CHECK_FALSE(l.seatGivenBack());
}
