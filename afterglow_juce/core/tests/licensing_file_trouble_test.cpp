// What Licensing does when its licence file or the machine's ID fails it: it says so, and tries
// again by itself.
#include "machine.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using afterglow::LicenseState;
using afterglow::Outcome;
using afterglow::test::kDay;
using afterglow::test::kHour;
using afterglow::test::World;
namespace outcome = afterglow::outcome;

namespace {
/// A format on m, activated with serial.
std::unique_ptr<afterglow::test::Format> activated(World& w, afterglow::test::Machine& m,
                                                   const std::string& serial) {
    auto f = m.format();
    (*f)->load(w.ms);
    REQUIRE((*f)->activate(serial, w.ms).kind == Outcome::Kind::Ok);
    return f;
}
} // namespace

TEST_CASE("a deactivation whose file stays says so, and removes it later", "[licensing][file]") {
    World w;
    auto& m = w.machine();
    w.api.addLicense("S");
    auto f = activated(w, m, "S");
    SECTION("the file can't be removed") {
        m.file->failRemoves = true;
    }
    SECTION("the lock is busy") {
        m.lock.available = false;
    }
    const auto out = (*f)->deactivate(w.ms);
    CHECK(out.kind == Outcome::Kind::Failed);
    CHECK(out.code == outcome::kNotSaved);
    CHECK(f->state() == LicenseState::Unlicensed); // the seat is free all the same
    REQUIRE(m.file->blob);

    w.run(*f, kHour); // never taken up again from the file it still is in
    CHECK(f->state() == LicenseState::Unlicensed);
    REQUIRE(m.file->blob);

    m.file->failRemoves = false;
    m.lock.available = true;
    w.run(*f, kHour);
    CHECK_FALSE(m.file->blob);
    CHECK(f->state() == LicenseState::Unlicensed);
}

TEST_CASE("a file owed for removal goes when another format activates", "[licensing][file]") {
    World w;
    auto& m = w.machine();
    w.api.addLicense("S");
    auto f = activated(w, m, "S");
    m.file->failRemoves = true;
    REQUIRE((*f)->deactivate(w.ms).code == outcome::kNotSaved);

    auto g = m.format();
    (*g)->load(w.ms);
    REQUIRE((*g)->activate("S", w.ms).kind == Outcome::Kind::Ok);
    m.file->failRemoves = false;
    w.run(*f, kHour);
    CHECK(m.file->blob); // another credential: not the file that was given back
    CHECK(f->state() == LicenseState::Licensed);
}

TEST_CASE("an offline request replaces a file owed for removal", "[licensing][file]") {
    World w;
    auto& m = w.machine();
    w.api.addLicense("S");
    auto f = activated(w, m, "S");
    m.file->failRemoves = true;
    REQUIRE((*f)->deactivate(w.ms).code == outcome::kNotSaved);
    REQUIRE((*f)->offlineRequest(w.ms).outcome.kind == Outcome::Kind::Ok);
    REQUIRE(m.file->blob);
    CHECK(m.file->blob->find("Credential: ") == std::string::npos);
}

TEST_CASE("a deactivation with no file has nothing to remove", "[licensing][file]") {
    World w;
    auto& m = w.machine();
    w.api.addLicense("S");
    auto f = m.format();
    (*f)->load(w.ms);
    m.file->failWrites = true;
    m.lock.available = false; // a folder nothing can be kept in
    (*f)->activate("S", w.ms);
    REQUIRE((*f)->unsaved());
    CHECK((*f)->deactivate(w.ms).kind == Outcome::Kind::Ok);
}

TEST_CASE("a machine ID that fails at the start is asked for again", "[licensing][file]") {
    World w;
    auto& m = w.machine();
    w.api.addLicense("S");
    activated(w, m, "S");
    const int calls = w.api.calls("/activations");

    afterglow::test::MemoryStorage storage(m.file);
    afterglow::test::FakeFingerprint fingerprint(m.machineId);
    afterglow::test::CountingEntropy entropy;
    fingerprint.failedReads = 1'000;
    afterglow::Licensing l(w.api.config(), {w.api, storage, m.lock, m.clock, fingerprint, entropy});
    CHECK(l.load(w.ms).code == outcome::kNoDeviceId);
    l.tick(w.ms);
    CHECK(l.snapshot().state != LicenseState::Licensed);

    fingerprint.failedReads = 0;
    SECTION("at the next tick") {
        const auto out = l.tick(w.ms);
        CHECK(out.transition.changed);
    }
    SECTION("when the customer checks") {
        CHECK(l.check(w.ms).kind == Outcome::Kind::Ok);
    }
    CHECK(l.snapshot().state == LicenseState::Licensed);
    CHECK(w.api.calls("/activations") == calls); // from the file: no seat taken again
}

// A scanner holds the file for a moment, or the host is out of file handles, as the plugin
// loads: offline there is no server to make up for it.
TEST_CASE("a licence file that can't be read at the start is read later", "[licensing][file]") {
    World w;
    auto& m = w.machine();
    w.api.addLicense("S");
    activated(w, m, "S");
    w.api.down = true;
    m.file->failReads = true;
    auto f = m.format();
    CHECK((*f)->load(w.ms).code == outcome::kUnreadable);
    const auto still = (*f)->tick(w.ms); // said once
    CHECK_FALSE(still.transition.changed);
    CHECK_FALSE(still.transition.showNotice);
    CHECK(f->state() == LicenseState::Unlicensed);
    m.file->failReads = false;
    SECTION("at the next tick") {
        const auto out = (*f)->tick(w.ms);
        CHECK(out.transition.changed);
        CHECK_FALSE(out.transition.showNotice);
    }
    SECTION("when the customer checks") {
        (*f)->check(w.ms);
    }
    SECTION("but not over a licence activated meanwhile") {
        w.api.down = false;
        w.api.addLicense("T");
        m.file->failReads = true;
        REQUIRE((*f)->activate("T", w.ms).kind == Outcome::Kind::Ok);
        m.file->failReads = false;
        const auto mine = (*f)->licenseId();
        (*f)->tick(w.ms);
        CHECK((*f)->licenseId() == mine);
    }
    CHECK(f->state() == LicenseState::Licensed);
}

// The server lent the seat for days, but the folder refused the file: written later, or as the
// host closes, or the next launch offline has no seat while the server counts the borrow.
TEST_CASE("a borrow that can't be saved is written later", "[licensing][file]") {
    World w;
    auto& m = w.machine();
    w.api.addLicense("F", true);
    auto f = activated(w, m, "F");
    const bool givenBack = GENERATE(false, true);
    if (givenBack) { // the file says so, and must not win over the seat taken again
        REQUIRE((*f)->release(w.ms).kind == Outcome::Kind::Ok);
    }
    m.file->failWrites = true;
    REQUIRE((*f)->borrow(7 * kDay, w.ms).kind == Outcome::Kind::Ok);
    CHECK((*f)->unsaved());
    (*f)->tick(w.ms);
    CHECK(f->state() == LicenseState::FloatingLeased);
    m.file->failWrites = false;
    if (GENERATE(false, true)) {
        (*f)->tick(w.ms);
    } else {
        (*f)->releaseOnClose(w.ms);
    }
    CHECK_FALSE((*f)->unsaved());
    CHECK((*f)->borrowed());
    w.api.down = true;
    w.pass(kDay);
    auto g = m.format();
    (*g)->load(w.ms);
    CHECK(g->state() == LicenseState::FloatingLeased);
    CHECK((*g)->borrowed());
}

TEST_CASE("a seat taken again that can't be saved gives way to another format's file",
          "[licensing][file]") {
    World w;
    auto& m = w.machine();
    w.api.addLicense("F", true);
    w.api.addLicense("S");
    auto f = activated(w, m, "F");
    REQUIRE((*f)->release(w.ms).kind == Outcome::Kind::Ok);
    m.file->failWrites = true;
    REQUIRE((*f)->lease(w.ms).kind == Outcome::Kind::Ok);
    REQUIRE((*f)->unsaved());
    m.file->failWrites = false;
    auto g = m.format();
    (*g)->load(w.ms);
    REQUIRE((*g)->activate("S", w.ms).kind == Outcome::Kind::Ok);
    (*f)->tick(w.ms);
    CHECK_FALSE((*f)->unsaved());
    CHECK((*f)->licenseId() == (*g)->licenseId());
    (*f)->tick(w.ms);
    CHECK(f->state() == LicenseState::Licensed);
}

TEST_CASE("a seat given back that can't be saved is written later", "[licensing][file]") {
    World w;
    auto& m = w.machine();
    w.api.addLicense("F", true);
    auto f = activated(w, m, "F");
    m.file->failWrites = true;
    REQUIRE((*f)->release(w.ms).code == outcome::kNotSaved);
    (*f)->tick(w.ms);
    CHECK((*f)->seatGivenBack()); // the file's old token doesn't take it up again
    m.file->failWrites = false;
    (*f)->tick(w.ms);
    CHECK_FALSE((*f)->unsaved());
    CHECK(afterglow::decodeLicenseCache(*m.file->blob)->released);
}

TEST_CASE("a borrow taken after giving the seat back plays offline", "[licensing][file]") {
    World w;
    auto& m = w.machine();
    w.api.addLicense("F", true);
    auto f = activated(w, m, "F");
    REQUIRE((*f)->release(w.ms).kind == Outcome::Kind::Ok);
    REQUIRE((*f)->borrow(7 * kDay, w.ms).kind == Outcome::Kind::Ok);
    CHECK(f->state() == LicenseState::FloatingLeased);
    w.api.down = true;
    w.pass(kHour);
    auto g = m.format();
    (*g)->load(w.ms);
    (*g)->tick(w.ms);
    CHECK(g->state() == LicenseState::FloatingLeased);
    CHECK((*g)->borrowed());
}

TEST_CASE("closing waits only briefly for the file's lock", "[licensing][file]") {
    World w;
    auto& m = w.machine();
    w.api.addLicense("S");
    auto f = m.format();
    (*f)->load(w.ms);
    m.lock.available = false; // another process holds it
    (*f)->activate("S", w.ms);
    REQUIRE(m.lock.lastWaitMs >= 1'000);
    (*f)->releaseOnClose(w.ms); // tries once more to write the seat
    CHECK((*f)->unsaved());
    CHECK(m.lock.lastWaitMs <= 250);
}

TEST_CASE("closing writes a seat the file never got", "[licensing][file]") {
    World w;
    auto& m = w.machine();
    w.api.addLicense("S");
    auto f = m.format();
    (*f)->load(w.ms);
    m.file->failWrites = true;
    (*f)->activate("S", w.ms);
    REQUIRE((*f)->unsaved());
    m.file->failWrites = false;
    (*f)->releaseOnClose(w.ms);
    CHECK_FALSE((*f)->unsaved());
    auto g = m.format();
    (*g)->load(w.ms);
    CHECK(g->state() == LicenseState::Licensed);
}
