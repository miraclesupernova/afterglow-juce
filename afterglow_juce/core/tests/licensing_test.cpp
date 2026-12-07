// A node-locked licence through its life: activation, daily checks, 14 days offline,
// revocation, a tampered file, a clock set back, trials and deactivation.
#include "afterglow/licensing.hpp"
#include "machine.hpp"

#include <catch2/catch_test_macros.hpp>

using afterglow::decodeLicenseCache;
using afterglow::kNever;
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

TEST_CASE("licensing: a fresh install is unlicensed and calls nobody", "[licensing]") {
    World w;
    auto f = w.machine().format();
    const Outcome out = (*f)->load(w.ms);
    CHECK(out.kind == Outcome::Kind::Ok);
    CHECK(f->state() == S::Unlicensed);
    CHECK_FALSE(out.transition.showNotice);
    w.run(*f, kDay, kHour);
    CHECK(w.api.requests().empty());
    CHECK((*f)->nextTickUnix() == kNever);
}

TEST_CASE("licensing: activation by serial, then a launch that needs no network", "[licensing]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = activated(w, m);
    const auto file = decodeLicenseCache(*m.file->blob);
    REQUIRE(file);
    CHECK(file->licenseId == (*f)->licenseId());
    CHECK(file->credential.rfind("agdc_", 0) == 0);
    CHECK(file->highWater == w.server.nowUnixSeconds()); // the token's iat, server time
    CHECK_FALSE(file->floating);
    CHECK_FALSE(m.lock.held);

    w.api.down = true; // the next launch, offline
    auto next = m.format();
    CHECK((*next)->load(w.ms).kind == Outcome::Kind::Ok);
    CHECK(next->state() == S::Licensed);
    CHECK((*next)->claims()->sub == (*f)->licenseId());
    (*next)->tick(w.ms);
    CHECK(w.api.calls("/validate") == 0); // not due for a day
    CHECK((*next)->nextTickUnix() == w.server.nowUnixSeconds() + afterglow::kRefreshSeconds);
}

TEST_CASE("licensing: a failed activation leaves the licence in hand alone", "[licensing]") {
    World w;
    w.api.addLicense("SERIAL-1");
    w.api.addLicense("FULL").maxActivations = 0;
    auto& m = w.machine();
    auto f = activated(w, m);
    const auto before = *m.file->blob;
    Outcome out = (*f)->activate("WRONG", w.ms);
    CHECK(out.kind == Outcome::Kind::Denied);
    CHECK(out.code == "NOT_FOUND");
    out = (*f)->activate("FULL", w.ms);
    CHECK(out.code == "TOO_MANY_ACTIVATIONS");
    w.api.down = true;
    CHECK((*f)->activate("SERIAL-1", w.ms).kind == Outcome::Kind::Unreachable);
    CHECK(f->state() == S::Licensed);
    CHECK(*m.file->blob == before);
}

TEST_CASE("licensing: online, one check a day", "[licensing]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto f = activated(w, w.machine());
    w.run(*f, 3 * kDay + kMinute, 10 * kMinute);
    CHECK(w.api.calls("/validate") == 3);
    CHECK(f->state() == S::Licensed);
}

TEST_CASE("licensing: survives 14 days offline, then expires, then recovers", "[licensing]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = activated(w, m);
    w.api.down = true;
    w.run(*f, kDay, kMinute);
    CHECK(f->state() == S::GracePeriod); // the first missed check
    w.run(*f, 12 * kDay, 10 * kMinute);
    CHECK(f->state() == S::GracePeriod);
    CHECK(afterglow::allowsNewSession((*f)->snapshot()));
    // Backoff caps retries at one an hour: no storm while offline.
    CHECK(w.api.calls("/validate") <= 13 * 24 + 8);

    auto relaunched = m.format(); // a launch on day 13, still offline
    (*relaunched)->load(w.ms);
    CHECK(relaunched->state() == S::Licensed);
    (*relaunched)->tick(w.ms);
    CHECK(relaunched->state() == S::GracePeriod);

    w.run(*f, kDay - kHour, 10 * kMinute); // just short of 14 days
    CHECK(f->state() == S::GracePeriod);
    w.pass(kHour);
    const Outcome out = (*f)->tick(w.ms);
    CHECK(f->state() == S::Expired);
    CHECK(out.transition.showNotice);

    w.api.down = false;
    w.run(*f, kHour, kMinute);
    CHECK(f->state() == S::Licensed);
}

TEST_CASE("licensing: a revocation lands at the next check, a reinstatement within the hour",
          "[licensing]") {
    World w;
    auto& lic = w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = activated(w, m);
    lic.code = "REVOKED";
    w.run(*f, kDay, 10 * kMinute);
    CHECK(f->state() == S::Revoked);
    auto relaunched = m.format(); // the denial is in the file: a restart does not undo it
    (*relaunched)->load(w.ms);
    CHECK(relaunched->state() == S::Revoked);
    lic.code = "VALID";
    w.run(*f, kHour + kMinute, kMinute);
    CHECK(f->state() == S::Licensed);
    lic.code = "SUSPENDED"; // a suspension denies the same way, until reinstated
    CHECK((*f)->check(w.ms).code == "SUSPENDED");
    CHECK(f->state() == S::Revoked);
}

TEST_CASE("licensing: a token grants only with the code VALID", "[licensing]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = m.format();
    (*f)->load(w.ms);
    w.api.tamper = [&](std::string& body) {
        w.api.resign(body, "\"code\":\"VALID\"", "\"code\":\"VALID_SOON\"");
    };
    const Outcome out = (*f)->activate("SERIAL-1", w.ms);
    CHECK(out.kind == Outcome::Kind::Denied);
    CHECK(f->state() == S::Unlicensed);
    CHECK_FALSE(m.file->blob);
}

TEST_CASE("licensing: a clock that ran fast and was put right is forgiven by the server",
          "[licensing]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = activated(w, m);
    m.clock.advance(12 * kHour); // the machine's clock runs fast for a while (no check due)
    (*f)->tick(w.ms);
    REQUIRE(w.api.calls("/validate") == 0);
    m.clock.advance(-12 * kHour); // and is corrected: behind the mark the guard saved
    const Outcome out = (*f)->tick(w.ms);
    CHECK(out.transition.showNotice);     // seen as a rollback,
    CHECK(w.api.calls("/validate") == 1); // so the server was asked at once,
    CHECK(f->state() == S::Licensed);     // and its fresh answer settled it.
    w.run(*f, kHour, 10 * kMinute);       // The server's time is the new mark:
    CHECK(w.api.calls("/validate") == 1); // no rollback on every tick after.
    CHECK(f->state() == S::Licensed);
}

TEST_CASE("licensing: a newer token in hand beats an older one in the file", "[licensing]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = activated(w, m);
    m.lock.available = false; // the daily check's answer cannot be saved
    w.run(*f, kDay, 10 * kMinute);
    REQUIRE(w.api.calls("/validate") == 1);
    m.lock.available = true;
    w.run(*f, kHour, 10 * kMinute);
    CHECK(w.api.calls("/validate") == 1); // the file's older token did not make it due again
    CHECK(f->state() == S::Licensed);
}

TEST_CASE("licensing: the licence file is trusted only as far as its signature", "[licensing]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    activated(w, m);
    std::string& blob = *m.file->blob;
    const auto at = blob.find("Token: ") + 20;
    blob[at] = blob[at] == 'A' ? 'B' : 'A'; // one byte of the token's payload
    auto f = m.format();
    (*f)->load(w.ms);
    CHECK(f->state() == S::Expired); // not Licensed, and not a free pass
    (*f)->tick(w.ms);
    CHECK(f->state() == S::Licensed); // the server's fresh word settles it

    m.file->blob = "Afterglow license cache\nVersion: 1\nToken: x\n"; // no licence in it
    auto g = m.format();
    Outcome out = (*g)->load(w.ms);
    CHECK(out.code == afterglow::outcome::kUnreadable);
    CHECK(g->state() == S::Unlicensed);
    CHECK(out.transition.showNotice);
    m.file->failReads = true;
    auto h = m.format();
    out = (*h)->load(w.ms);
    CHECK(out.code == afterglow::outcome::kUnreadable);
    CHECK(h->state() == S::Unlicensed);
}

TEST_CASE("licensing: a clock set back ends offline trust until the server answers",
          "[licensing]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = activated(w, m);
    w.pass(kHour);
    w.api.down = true;
    m.clock.advance(-2 * kDay);
    const Outcome out = (*f)->tick(w.ms);
    CHECK(f->state() == S::Expired);
    CHECK(out.transition.showNotice);
    w.run(*f, kHour, kMinute); // offline, nothing restores trust
    CHECK(f->state() == S::Expired);
    w.api.down = false;
    w.run(*f, kHour, kMinute); // a fresh answer, judged on the server's clock
    CHECK(f->state() == S::Licensed);
}

TEST_CASE("licensing: a build whose configuration cannot work says so at load", "[licensing]") {
    World w;
    auto& m = w.machine();
    auto config = w.api.config();
    config.publishableKey = "agsk_test_a_secret_key"; // not a publishable key
    MemoryStorage storage(m.file);
    FakeFingerprint fingerprint(kMachineA);
    CountingEntropy entropy;
    afterglow::Licensing l(
        config, afterglow::LicensingPorts{w.api, storage, m.lock, m.clock, fingerprint, entropy});
    const Outcome out = l.load(w.ms);
    CHECK(out.code == afterglow::outcome::kBadConfig);
    CHECK(l.snapshot().state == S::Unlicensed);
    // Not NO_DEVICE_ID: the machine is fine; the build is not.
    CHECK(l.activate("SERIAL-1", w.ms).code == afterglow::outcome::kBadConfig);
    CHECK(l.startTrial("me@example.com", w.ms).code == afterglow::outcome::kBadConfig);
    CHECK(w.api.requests().empty());
}

TEST_CASE("licensing: a live build does not trust a test-mode licence file", "[licensing]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    activated(w, m); // a test-mode activation in the shared folder
    auto config = w.api.config();
    config.publishableKey = "agpk_live_fake";
    MemoryStorage storage(m.file);
    FakeFingerprint fingerprint(kMachineA);
    CountingEntropy entropy;
    afterglow::Licensing live(
        config, afterglow::LicensingPorts{w.api, storage, m.lock, m.clock, fingerprint, entropy});
    live.load(w.ms);
    CHECK(live.snapshot().state == S::Expired);
}

TEST_CASE("licensing: without a machine ID nothing activates, and it says why", "[licensing]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto f = w.machine("").format();
    Outcome out = (*f)->load(w.ms);
    CHECK(out.code == afterglow::outcome::kNoDeviceId);
    CHECK(f->state() == S::Unlicensed);
    out = (*f)->activate("SERIAL-1", w.ms);
    CHECK(out.code == afterglow::outcome::kNoDeviceId);
    CHECK(w.api.requests().empty());
}

TEST_CASE("licensing: the seller's own ID, or the computer's name, is what the server gets",
          "[licensing]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine("");
    MemoryStorage storage(m.file);
    CountingEntropy entropy;
    for (const bool seller : {true, false}) {
        INFO("seller " << seller);
        FakeFingerprint fingerprint(std::nullopt); // no platform machine ID either way
        if (seller) {
            fingerprint.seller = "studio-license-7f3a9c21";
        } else {
            fingerprint.name = "studio";
        }
        afterglow::Licensing l(
            w.api.config(),
            afterglow::LicensingPorts{w.api, storage, m.lock, m.clock, fingerprint, entropy});
        l.load(w.ms);
        REQUIRE(l.activate("SERIAL-1", w.ms).kind == Outcome::Kind::Ok);
        const std::string& body = w.api.requests().back().body;
        CHECK(body.find(seller ? "\"device_id\":\"agp1_" : "\"device_id\":\"agn1_") !=
              std::string::npos);
        CHECK(body.find("studio") == std::string::npos);     // derived, never sent as it is
        CHECK(l.deactivate(w.ms).kind == Outcome::Kind::Ok); // frees the seat for the next
    }
}

TEST_CASE("licensing: a busy lock does not lose an activation", "[licensing]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = m.format();
    (*f)->load(w.ms);
    m.lock.available = false;
    const Outcome out = (*f)->activate("SERIAL-1", w.ms);
    CHECK(out.kind == Outcome::Kind::Ok);
    CHECK(out.code == afterglow::outcome::kNotSaved);
    CHECK(f->state() == S::Licensed);
    CHECK_FALSE(m.file->blob);
    (*f)->tick(w.ms); // still busy: not taken for a deactivation by another format
    CHECK(f->state() == S::Licensed);
    m.lock.available = true;
    (*f)->tick(w.ms);
    CHECK(f->state() == S::Licensed);
    REQUIRE(m.file->blob);
    CHECK(decodeLicenseCache(*m.file->blob)->licenseId == (*f)->licenseId());
}

TEST_CASE("licensing: a clock set back before launch is caught at load", "[licensing]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = activated(w, m);
    w.run(*f, 2 * kHour, 10 * kMinute); // the guard's mark is saved as time passes
    w.api.down = true;
    m.clock.advance(-kHour);
    auto relaunched = m.format();
    const Outcome out = (*relaunched)->load(w.ms);
    CHECK(relaunched->state() == S::Expired); // not Licensed, even before the first tick
    CHECK(out.transition.showNotice);
}

TEST_CASE("licensing: a trial: started, used up, extended, bought", "[licensing]") {
    World w;
    w.api.trialSeconds = 7 * kDay;
    w.api.addLicense("SERIAL-1");
    auto f = w.machine().format();
    (*f)->load(w.ms);
    CHECK((*f)->startTrial("me@example.com", w.ms).kind == Outcome::Kind::Ok);
    CHECK(f->state() == S::Trial);
    CHECK((*f)->claims()->trial);
    w.run(*f, 7 * kDay, 10 * kMinute);
    CHECK(f->state() == S::Expired);
    const Outcome used = (*f)->startTrial("", w.ms);
    CHECK(used.code == "TRIAL_USED");
    CHECK(f->state() == S::Expired);
    w.api.license((*f)->licenseId()).expiresAt += 7 * kDay; // the seller extends it
    w.run(*f, kHour + kMinute, kMinute);
    CHECK(f->state() == S::Trial);
    CHECK((*f)->activate("SERIAL-1", w.ms).kind == Outcome::Kind::Ok);
    CHECK(f->state() == S::Licensed);
    CHECK_FALSE((*f)->claims()->trial);
}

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
    m.file->beforeRead = [&, reads = m.file->reads]() {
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

TEST_CASE("licensing: a seat the seller removed ends at the next check", "[licensing]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto f = activated(w, w.machine());
    w.api.removeSeat((*f)->licenseId(), deviceIdFor(kMachineA));
    w.run(*f, kDay, 10 * kMinute);
    CHECK(f->state() == S::Unlicensed);
    CHECK(w.api.calls("/validate") == 1);
}
