// Removing the licence from this computer: the seat is freed, once, and the customer is told
// when it isn't.
#include "afterglow/licensing.hpp"
#include "machine.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using afterglow::decodeLicenseCache;
using afterglow::Outcome;
using S = afterglow::LicenseState;
using namespace afterglow::test;

namespace {
std::unique_ptr<Format> activated(World& w, Machine& m, const std::string& serial = "SERIAL-1") {
    auto f = m.format();
    (*f)->load(w.ms);
    const Outcome out = (*f)->activate(serial, w.ms);
    REQUIRE(out.kind == Outcome::Kind::Ok);
    REQUIRE(f->state() == S::Licensed);
    return f;
}
} // namespace

TEST_CASE("licensing: deactivation frees the seat and forgets the licence", "[licensing]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = activated(w, m);
    w.api.down = true;
    CHECK((*f)->deactivate(w.ms).kind == Outcome::Kind::Unreachable);
    CHECK(f->state() == S::Licensed); // nothing changes until the server agrees
    w.api.down = false;
    const Outcome out = (*f)->deactivate(w.ms);
    CHECK(out.kind == Outcome::Kind::Ok);
    CHECK(f->state() == S::Unlicensed);
    CHECK_FALSE(m.file->blob);
    CHECK((*f)->licenseId().empty());
    CHECK((*f)->deactivate(w.ms).code == afterglow::outcome::kNoLicense);

    // Another format activates again while this one deactivates: its new file stays.
    auto h = activated(w, m);
    m.file->beforeRead = [&, reads = m.file->reads.load()]() {
        if (m.file->reads == reads + 2) { // after deactivate's sync, before its removal
            auto other = decodeLicenseCache(*m.file->blob);
            other->credential = "agdc_bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";
            m.file->blob = afterglow::encodeLicenseCache(*other);
        }
    };
    CHECK((*h)->deactivate(w.ms).kind == Outcome::Kind::Ok);
    m.file->beforeRead = nullptr;
    CHECK(m.file->blob);
    m.file->blob.reset();

    // The seller already removed it: the API's "no such credential" means done.
    auto g = activated(w, m);
    w.api.removeSeat((*g)->licenseId(), deviceIdFor(kMachineA));
    CHECK((*g)->deactivate(w.ms).kind == Outcome::Kind::Ok);
    CHECK(g->state() == S::Unlicensed);
    CHECK_FALSE(m.file->blob);
}

TEST_CASE("licensing: a deactivation whose answer was lost is done when repeated", "[licensing]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = activated(w, m);
    w.api.loseAnswer = true; // the server frees the seat; the plugin never hears it
    REQUIRE((*f)->deactivate(w.ms).kind == Outcome::Kind::Unreachable);
    REQUIRE(m.file->blob);
    if (GENERATE(false, true)) { // the plugin was loaded again meanwhile
        f = m.format();
        (*f)->load(w.ms);
    }
    // Why the computer holds no seat doesn't matter, nor that the licence has ended since.
    w.api.license((*f)->licenseId()).code = GENERATE("VALID", "REVOKED");
    const Outcome out = (*f)->deactivate(w.ms);
    CHECK(out.kind == Outcome::Kind::Ok);
    CHECK(out.code.empty());
    CHECK(f->state() == S::Unlicensed);
    CHECK_FALSE(m.file->blob);
}

TEST_CASE("licensing: deactivating doesn't claim to free another activation's seat",
          "[licensing]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = activated(w, m);
    const auto ours = *m.file->blob;
    auto again = activated(w, m); // this computer, in another user account: a new credential
    m.file->blob = ours;
    const std::string license((*f)->licenseId());
    SECTION("the server can't be asked: nothing is forgotten") {
        w.api.tamper = [](std::string& body) { body = "{"; };
        const Outcome out = (*f)->deactivate(w.ms);
        CHECK(out.kind == Outcome::Kind::Unreachable);
        CHECK(f->state() == S::Licensed);
        CHECK(m.file->blob);
    }
    SECTION("the seat is still held") {
        w.api.license(license).code =
            GENERATE("VALID", "TOO_MANY_ACTIVATIONS", "NO_SEATS_AVAILABLE");
        const Outcome out = (*f)->deactivate(w.ms);
        CHECK(out.kind == Outcome::Kind::Failed);
        CHECK(out.code == afterglow::outcome::kSeatStillHeld);
        CHECK(f->state() == S::Unlicensed);
        CHECK_FALSE(m.file->blob);
        CHECK(w.api.holdsSeat(license, deviceIdFor(kMachineA)));
        // What the words tell the customer to do.
        w.api.license(license).code = "VALID";
        REQUIRE((*f)->activate("SERIAL-1", w.ms).kind == Outcome::Kind::Ok);
        CHECK((*f)->deactivate(w.ms).kind == Outcome::Kind::Ok);
        CHECK_FALSE(w.api.holdsSeat(license, deviceIdFor(kMachineA)));
    }
}

TEST_CASE("licensing: a deactivation past the month's cap keeps the licence", "[licensing]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = activated(w, m);
    w.api.license((*f)->licenseId()).deactivationsLeft = 0;
    const auto before = *m.file->blob;
    const Outcome out = (*f)->deactivate(w.ms);
    CHECK(out.kind == Outcome::Kind::Refused);
    CHECK(out.code == "DEACTIVATION_LIMIT");
    CHECK(out.resetsAtUnix == 1'796'083'200); // 2026-12-01T00:00:00Z, from the answer's meta
    CHECK(f->state() == S::Licensed);         // the seat is still this computer's
    CHECK_FALSE((*f)->licenseId().empty());
    CHECK(*m.file->blob == before);
}
