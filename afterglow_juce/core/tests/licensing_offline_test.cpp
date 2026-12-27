// Offline activation: an air-gapped machine writes a device request, the customer brings back
// a licence file, and it works for the file's length with no grace period and no reliance on
// a synced clock.
#include "afterglow/licensing.hpp"
#include "afterglow/offline_file.hpp"
#include "machine.hpp"

#include <catch2/catch_test_macros.hpp>

using afterglow::decodeLicenseCache;
using afterglow::Outcome;
using S = afterglow::LicenseState;
using namespace afterglow::test;
namespace oc = afterglow::outcome;

namespace {
constexpr std::int64_t kThirtyDays = 30 * kDay;

struct AirGapped {
    World w;
    Machine& m = w.machine();
    std::unique_ptr<Format> f = m.format();
    AirGapped() {
        w.api.addLicense("SERIAL-1");
        w.api.down = true; // this machine never reaches the server
        (*f)->load(w.ms);
    }
    std::string request() {
        const auto r = (*f)->offlineRequest(w.ms);
        REQUIRE(r.outcome.kind == Outcome::Kind::Ok);
        return r.text;
    }
};
} // namespace

TEST_CASE("offline: request, file, licensed for the file's length with no grace", "[offline]") {
    AirGapped t;
    const std::string request = t.request();
    const auto parsed = afterglow::parseDeviceRequest(request);
    REQUIRE(parsed);
    CHECK(parsed->deviceId == deviceIdFor(kMachineA));
    CHECK(parsed->productId == t.w.api.config().productId);
    CHECK(decodeLicenseCache(*t.m.file->blob)->offlineRequest == parsed->nonce);

    const std::string file = t.w.api.offlineLicenseFile("SERIAL-1", request, kThirtyDays);
    const Outcome out = (*t.f)->importLicenseFile(file, t.w.ms);
    CHECK(out.kind == Outcome::Kind::Ok);
    CHECK(t.f->state() == S::Licensed);
    CHECK((*t.f)->claims()->offline);
    const auto stored = decodeLicenseCache(*t.m.file->blob);
    CHECK(stored->licenseId == (*t.f)->licenseId());
    CHECK(stored->offlineRequest.empty()); // answered

    t.w.run(*t.f, kThirtyDays - kHour, kHour);
    CHECK(t.f->state() == S::Licensed); // never GracePeriod: the file's end is the deadline
    auto relaunched = t.m.format();
    (*relaunched)->load(t.w.ms);
    CHECK(relaunched->state() == S::Licensed);
    CHECK(decodeLicenseCache(*t.m.file->blob)->offlineRequest.empty()); // after its saves too
    t.w.run(*t.f, 2 * kHour, kHour);
    CHECK(t.f->state() == S::Expired);
}

TEST_CASE("offline: the answer can come after a restart, to another format", "[offline]") {
    AirGapped t;
    const std::string request = t.request();
    auto other = t.m.format(); // the AU asked; the VST3, launched later, imports
    const Outcome loaded = (*other)->load(t.w.ms);
    CHECK(other->state() == S::Unlicensed);
    CHECK(loaded.kind == Outcome::Kind::Ok); // a pending request is not an unreadable file
    CHECK_FALSE(loaded.transition.showNotice);
    const auto file = t.w.api.offlineLicenseFile("SERIAL-1", request, kThirtyDays);
    CHECK((*other)->importLicenseFile(file, t.w.ms).kind == Outcome::Kind::Ok);
    CHECK(other->state() == S::Licensed);
    (*t.f)->tick(t.w.ms); // and the first format takes it from the file
    CHECK((*t.f)->licenseId() == (*other)->licenseId());
}

TEST_CASE("offline: the latest request wins, whichever format wrote it", "[offline]") {
    AirGapped t;
    t.request(); // the first format asks, and remembers its nonce
    auto other = t.m.format();
    (*other)->load(t.w.ms);
    const std::string later = (*other)->offlineRequest(t.w.ms).text; // then the other asks again
    const auto file = t.w.api.offlineLicenseFile("SERIAL-1", later, kThirtyDays);
    CHECK((*t.f)->importLicenseFile(file, t.w.ms).kind == Outcome::Kind::Ok);
}

TEST_CASE("offline: a file whose token is not an offline one is refused", "[offline]") {
    AirGapped t;
    const auto file = t.w.api.offlineLicenseFile("SERIAL-1", t.request(), 0);
    CHECK((*t.f)->importLicenseFile(file, t.w.ms).code == oc::kFileInvalid);
}

TEST_CASE("offline: a file that does not answer this machine's request is refused", "[offline]") {
    AirGapped t;
    CHECK((*t.f)->importLicenseFile("not a license file", t.w.ms).code == oc::kFileInvalid);
    const std::string first = t.request();
    const auto stale = t.w.api.offlineLicenseFile("SERIAL-1", first, kThirtyDays);
    t.request(); // a new request replaces the first: its answer no longer fits
    CHECK((*t.f)->importLicenseFile(stale, t.w.ms).code == oc::kFileInvalid);

    auto& b = t.w.machine(kMachineB); // another machine's request and file
    auto other = b.format();
    (*other)->load(t.w.ms);
    const auto theirs =
        t.w.api.offlineLicenseFile("SERIAL-1", (*other)->offlineRequest(t.w.ms).text, kThirtyDays);
    CHECK((*t.f)->importLicenseFile(theirs, t.w.ms).code == oc::kFileInvalid);

    std::string tampered = t.w.api.offlineLicenseFile("SERIAL-1", t.request(), kThirtyDays);
    const auto at = tampered.find("\n\n") + 40;
    tampered[at] = tampered[at] == 'A' ? 'B' : 'A';
    CHECK((*t.f)->importLicenseFile(tampered, t.w.ms).code == oc::kFileInvalid);
    CHECK(t.f->state() == S::Unlicensed);
}

TEST_CASE("offline: nothing to import without a request", "[offline]") {
    AirGapped t;
    auto& b = t.w.machine(kMachineB);
    auto other = b.format();
    (*other)->load(t.w.ms);
    const auto file =
        t.w.api.offlineLicenseFile("SERIAL-1", (*other)->offlineRequest(t.w.ms).text, kThirtyDays);
    CHECK((*t.f)->importLicenseFile(file, t.w.ms).code == oc::kNoRequest);
}

TEST_CASE("offline: an unsynced clock is not a rollback; setting it back is", "[offline]") {
    AirGapped t;
    t.m.clock.advance(-20 * kHour); // the studio PC runs 20 hours behind the server
    const auto file = t.w.api.offlineLicenseFile("SERIAL-1", t.request(), kThirtyDays);
    REQUIRE((*t.f)->importLicenseFile(file, t.w.ms).kind == Outcome::Kind::Ok);
    t.w.run(*t.f, 2 * kHour, 10 * kMinute);
    CHECK(t.f->state() == S::Licensed);
    t.m.clock.advance(-kDay); // and now someone sets it back
    (*t.f)->tick(t.w.ms);
    CHECK(t.f->state() == S::Expired);
}

TEST_CASE("offline: a request leaves the licence in hand, and survives its saves", "[offline]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = m.format();
    (*f)->load(w.ms);
    REQUIRE((*f)->activate("SERIAL-1", w.ms).kind == Outcome::Kind::Ok);
    const auto r = (*f)->offlineRequest(w.ms);
    REQUIRE(r.outcome.kind == Outcome::Kind::Ok);
    CHECK(f->state() == S::Licensed);
    w.run(*f, afterglow::kRefreshSeconds + kMinute, 10 * kMinute); // a daily check saves
    const auto stored = decodeLicenseCache(*m.file->blob);
    CHECK(stored->licenseId == (*f)->licenseId());
    CHECK_FALSE(stored->offlineRequest.empty());
}

TEST_CASE("offline: a year's file outlives an afternoon online", "[offline]") {
    AirGapped t;
    const auto file = t.w.api.offlineLicenseFile("SERIAL-1", t.request(), 365 * kDay);
    REQUIRE((*t.f)->importLicenseFile(file, t.w.ms).kind == Outcome::Kind::Ok);
    const auto fileExp = (*t.f)->claims()->exp;
    const auto fileToken = decodeLicenseCache(*t.m.file->blob)->token;

    t.w.api.down = false; // the studio PC is on the network for one afternoon
    t.w.run(*t.f, kDay + kHour, 10 * kMinute);
    REQUIRE(t.w.api.calls("/validate") > 0);
    CHECK((*t.f)->claims()->exp == fileExp);
    CHECK((*t.f)->claims()->offline);
    CHECK(decodeLicenseCache(*t.m.file->blob)->token == fileToken);
    // The answer's decision moves the schedule on: no call every tick.
    const auto calls = t.w.api.calls("/validate");
    t.w.run(*t.f, 6 * kHour, 10 * kMinute);
    CHECK(t.w.api.calls("/validate") == calls);

    t.w.api.down = true; // and off the network for good
    t.w.run(*t.f, 30 * kDay, kHour);
    CHECK(t.f->state() == S::Licensed); // 30 days into a one-year file
    auto relaunched = t.m.format();
    (*relaunched)->load(t.w.ms);
    CHECK(relaunched->state() == S::Licensed);
}

TEST_CASE("offline: a denial online replaces the file's token", "[offline]") {
    AirGapped t;
    const auto file = t.w.api.offlineLicenseFile("SERIAL-1", t.request(), 365 * kDay);
    REQUIRE((*t.f)->importLicenseFile(file, t.w.ms).kind == Outcome::Kind::Ok);
    t.w.api.license((*t.f)->licenseId()).code = "REVOKED"; // refunded
    t.w.api.down = false;
    const Outcome out = (*t.f)->check(t.w.ms);
    CHECK(out.code == "REVOKED");
    CHECK(t.f->state() == S::Revoked);
    CHECK_FALSE((*t.f)->claims()->offline);
    t.w.api.down = true;
    auto relaunched = t.m.format();
    (*relaunched)->load(t.w.ms);
    CHECK(relaunched->state() == S::Revoked); // the file's year is gone with it
}

TEST_CASE("offline: an imported file's end is judged on this machine's own clock", "[offline]") {
    AirGapped t;
    t.m.clock.advance(-20 * kHour); // the studio PC runs 20 hours behind the server
    const auto file = t.w.api.offlineLicenseFile("SERIAL-1", t.request(), kThirtyDays);
    REQUIRE((*t.f)->importLicenseFile(file, t.w.ms).kind == Outcome::Kind::Ok);
    const auto exp = (*t.f)->claims()->exp;
    // No skew is measured from a file: its machine never reached the server, so the server's
    // clock passing the end means nothing here until this machine's does.
    while (t.w.server.nowUnixSeconds() < exp + kHour) {
        t.w.pass(kHour);
        (*t.f)->tick(t.w.ms);
    }
    CHECK(t.f->state() == S::Licensed);
    t.w.run(*t.f, 20 * kHour, kHour);
    CHECK(t.f->state() == S::Expired);
}

TEST_CASE("offline: a file imported in one format unlocks the others that are open", "[offline]") {
    AirGapped t;
    auto other = t.m.format(); // the AU, open beside it and never reaching the server either
    (*other)->load(t.w.ms);
    REQUIRE(other->state() == S::Unlicensed);
    const auto first = t.w.api.offlineLicenseFile("SERIAL-1", t.request(), kThirtyDays);
    REQUIRE((*t.f)->importLicenseFile(first, t.w.ms).kind == Outcome::Kind::Ok);
    CHECK((*other)->tick(t.w.ms).transition.changed);
    CHECK(other->state() == S::Licensed);

    t.w.run(*other, kThirtyDays + kHour, kHour);
    (*t.f)->tick(t.w.ms);
    REQUIRE(other->state() == S::Expired); // and the next file does the same after an end
    REQUIRE(t.f->state() == S::Expired);
    const auto next = t.w.api.offlineLicenseFile("SERIAL-1", t.request(), kThirtyDays);
    REQUIRE((*t.f)->importLicenseFile(next, t.w.ms).kind == Outcome::Kind::Ok);
    (*other)->tick(t.w.ms);
    CHECK(other->state() == S::Licensed);
}

TEST_CASE("offline: an old file put back lifts no denial the server sent since", "[offline]") {
    AirGapped t;
    const auto file = t.w.api.offlineLicenseFile("SERIAL-1", t.request(), 365 * kDay);
    REQUIRE((*t.f)->importLicenseFile(file, t.w.ms).kind == Outcome::Kind::Ok);
    const std::string kept = *t.m.file->blob;
    t.w.pass(kHour);
    t.w.api.license((*t.f)->licenseId()).code = "REVOKED";
    t.w.api.down = false;
    (*t.f)->check(t.w.ms);
    REQUIRE(t.f->state() == S::Revoked);
    t.w.api.down = true;
    t.m.file->blob = kept;
    (*t.f)->tick(t.w.ms);
    CHECK(t.f->state() == S::Revoked);
    // Nor as another seat's: the licence is what was denied.
    auto parsed = decodeLicenseCache(kept);
    parsed->credential.back() = parsed->credential.back() == 'a' ? 'b' : 'a';
    t.m.file->blob = afterglow::encodeLicenseCache(*parsed);
    (*t.f)->tick(t.w.ms);
    CHECK(t.f->state() == S::Revoked);
}

TEST_CASE("offline: an online format's token still lifts nothing by itself", "[offline]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = m.format();
    auto other = m.format();
    (*f)->load(w.ms);
    (*other)->load(w.ms);
    REQUIRE((*f)->activate("SERIAL-1", w.ms).kind == Outcome::Kind::Ok);
    w.api.down = true;
    (*other)->tick(w.ms);
    CHECK(other->state() == S::Unlicensed);
}

TEST_CASE("offline: with the clock set back, an imported file unlocks no other format",
          "[offline]") {
    AirGapped t;
    auto other = t.m.format();
    (*other)->load(t.w.ms);
    const auto first = t.w.api.offlineLicenseFile("SERIAL-1", t.request(), kThirtyDays);
    REQUIRE((*t.f)->importLicenseFile(first, t.w.ms).kind == Outcome::Kind::Ok);
    t.w.run(*other, kThirtyDays + kHour, kHour);
    REQUIRE(other->state() == S::Expired);
    t.m.clock.advance(10 * kDay);
    (*other)->tick(t.w.ms); // the AU has seen a day ten days from now
    t.m.clock.advance(-10 * kDay);
    const auto next = t.w.api.offlineLicenseFile("SERIAL-1", t.request(), kThirtyDays);
    REQUIRE((*t.f)->importLicenseFile(next, t.w.ms).kind == Outcome::Kind::Ok);
    (*other)->check(t.w.ms); // reads the file; the clock guard's own turn is the next tick
    CHECK(other->state() == S::Expired);
}
