// A machine whose clock is off: a fresh answer is judged on the server's clock and
// measures the skew, so a fast clock still hears a denial, activates, and calls on the normal
// interval; a slow one does not stretch a licence once offline.
#include "afterglow/licensing.hpp"
#include "machine.hpp"

#include <catch2/catch_test_macros.hpp>

using afterglow::Outcome;
using S = afterglow::LicenseState;
using namespace afterglow::test;

namespace {
std::unique_ptr<Format> activated(World& w, Machine& m) {
    auto f = m.format();
    (*f)->load(w.ms);
    REQUIRE((*f)->activate("SERIAL-1", w.ms).kind == Outcome::Kind::Ok);
    REQUIRE(f->state() == S::Licensed);
    return f;
}
} // namespace

TEST_CASE("clock: a machine two hours fast still hears a revocation", "[clock]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    m.clock.advance(2 * kHour); // past a denial token's hour
    auto f = activated(w, m);
    w.api.license((*f)->licenseId()).code = "REVOKED";
    const Outcome out = (*f)->check(w.ms);
    CHECK(out.kind == Outcome::Kind::Denied);
    CHECK(out.code == "REVOKED");
    CHECK(f->state() == S::Revoked);
}

TEST_CASE("clock: a machine fifteen days fast activates and stays licensed", "[clock]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    m.clock.advance(15 * kDay); // past the grace a valid token lasts
    auto f = activated(w, m);
    w.run(*f, 2 * kHour);
    CHECK(f->state() == S::Licensed);
    CHECK(w.api.calls("/validate") == 0); // its answer is a day good, on the server's clock
}

TEST_CASE("clock: two days fast, a launch validates once, then daily", "[clock]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    activated(w, m);
    m.clock.advance(2 * kDay); // the clock jumps ahead; the server's day has not passed
    auto relaunched = m.format();
    (*relaunched)->load(w.ms);
    w.run(*relaunched, 6 * kHour);
    CHECK(w.api.calls("/validate") == 1); // the token looked due; the answer says when
    CHECK(relaunched->state() == S::Licensed);
    // The worker sleeps on this machine's clock: the next call is about a day from now on it.
    const auto wait = (*relaunched)->nextTickUnix() - m.clock.nowUnixSeconds();
    CHECK(wait > 17 * kHour);
    CHECK(wait <= kDay);
    w.run(*relaunched, kDay);
    CHECK(w.api.calls("/validate") == 2);
}

TEST_CASE("clock: a slow clock does not stretch a licence offline", "[clock]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    m.clock.advance(-3 * kDay);
    auto f = activated(w, m);
    w.api.down = true;
    w.run(*f, kGrace - 2 * kDay, kHour); // on the server's clock: past the refresh, in grace
    CHECK(f->state() == S::GracePeriod);
    w.run(*f, 3 * kDay, kHour); // the grace is over on the server's clock, not on this one
    CHECK(f->state() == S::Expired);
}

TEST_CASE("clock: a captured answer to another request is refused", "[clock]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = activated(w, m);
    std::string replayed;
    w.api.tamper = [&](std::string& body) {
        if (replayed.empty()) {
            replayed = body; // the first answer, captured
        } else {
            body = replayed; // then replayed to every later request
        }
    };
    REQUIRE((*f)->check(w.ms).kind == Outcome::Kind::Ok);
    w.api.license((*f)->licenseId()).code = "REVOKED";
    w.pass(2 * kHour);
    const Outcome out = (*f)->check(w.ms);
    CHECK(out.kind == Outcome::Kind::Unreachable); // its nonce answers another request
    CHECK(f->state() == S::Licensed);
}

TEST_CASE("clock: an answer held on the way does not turn its delay into licence time", "[clock]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = activated(w, m);
    const std::int64_t signedAt = w.server.nowUnixSeconds();
    bool held = false;
    w.api.tamper = [&](std::string&) {
        if (!held) {
            held = true;
            w.pass(10 * kDay); // a proxy keeps the signed answer ten days before passing it on
        }
    };
    REQUIRE((*f)->check(w.ms).kind == Outcome::Kind::Ok);
    w.api.tamper = nullptr;
    w.api.down = true;
    // Its exp is its signing time plus the grace: past that, offline, the licence ends.
    while (w.server.nowUnixSeconds() < signedAt + kGrace + kHour) {
        w.pass(kHour);
        (*f)->tick(w.ms);
    }
    CHECK(f->state() == S::Expired);
}

TEST_CASE("clock: relicensed online after a rollback, a launch offline is still rolled back",
          "[clock]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = activated(w, m);
    w.pass(kHour);
    w.api.down = true;
    m.clock.advance(-2 * kDay);
    (*f)->tick(w.ms);
    REQUIRE(f->state() == S::Expired);
    w.api.down = false;
    w.run(*f, kHour); // online: the server's answer relicenses this launch
    REQUIRE(f->state() == S::Licensed);
    w.api.down = true;
    auto relaunched = m.format(); // offline, the clock still two days behind
    (*relaunched)->load(w.ms);
    w.run(*relaunched, kHour);
    CHECK(relaunched->state() == S::Expired); // only a fresh answer measures the skew
}

// SDK-5: a licence the clock guard ended says the clock is behind, not that it expired; a
// fresh answer clears that, and a licence that really ended is not blamed on the clock.
TEST_CASE("clock: the guard says the clock is behind, until the server answers", "[clock]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = activated(w, m);
    CHECK_FALSE((*f)->clockBehind());
    w.pass(kHour);
    w.api.down = true;
    m.clock.advance(-2 * kDay);
    (*f)->tick(w.ms);
    REQUIRE(f->state() == S::Expired);
    CHECK((*f)->clockBehind());
    auto relaunched = m.format(); // the stored token is from the future, as this clock sees it
    (*relaunched)->load(w.ms);
    CHECK(relaunched->state() == S::Expired);
    CHECK((*relaunched)->clockBehind());
    w.api.down = false;
    w.run(*f, kHour);
    REQUIRE(f->state() == S::Licensed);
    CHECK_FALSE((*f)->clockBehind());
}

TEST_CASE("clock: the server saying expired is not the clock", "[clock]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = activated(w, m);
    w.api.down = true;
    m.clock.advance(-2 * kDay);
    (*f)->tick(w.ms);
    REQUIRE((*f)->clockBehind());
    w.api.down = false;
    w.api.license((*f)->licenseId()).code = "EXPIRED";
    w.run(*f, kHour);
    CHECK(f->state() == S::Expired);
    CHECK_FALSE((*f)->clockBehind()); // the server's answer: it ended
}

TEST_CASE("clock: a stored token issued ahead of this clock is the clock, without the mark",
          "[clock]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    activated(w, m);
    auto file = afterglow::decodeLicenseCache(*m.file->blob);
    REQUIRE(file);
    file->highWater = 0; // only the token's iat can tell
    m.file->blob = *afterglow::encodeLicenseCache(*file);
    w.api.down = true;
    m.clock.advance(-2 * kDay);
    auto relaunched = m.format();
    (*relaunched)->load(w.ms);
    CHECK(relaunched->state() == S::Expired);
    CHECK((*relaunched)->clockBehind());
}

TEST_CASE("clock: a licence that really ended is not blamed on the clock", "[clock]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = activated(w, m);
    w.api.down = true;
    w.run(*f, kGrace + kHour, kHour);
    REQUIRE(f->state() == S::Expired);
    m.clock.advance(-2 * kDay); // set back afterwards: the guard trips, the licence had ended
    (*f)->tick(w.ms);
    CHECK(f->state() == S::Expired);
    CHECK_FALSE((*f)->clockBehind());
    auto relaunched = m.format(); // reopened: the saved mark is past the token's end
    (*relaunched)->load(w.ms);
    CHECK(relaunched->state() == S::Expired);
    CHECK_FALSE((*relaunched)->clockBehind());
}

TEST_CASE("clock: a revoked licence reopened with the clock behind stays revoked", "[clock]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = activated(w, m);
    w.api.license((*f)->licenseId()).code = "REVOKED";
    (*f)->check(w.ms);
    REQUIRE(f->state() == S::Revoked);
    w.api.down = true;
    m.clock.advance(-2 * kDay); // the denial's token is now from the future
    auto relaunched = m.format();
    (*relaunched)->load(w.ms);
    CHECK(relaunched->state() == S::Revoked);
    CHECK_FALSE((*relaunched)->clockBehind());
}

TEST_CASE("clock: a token from the future that had ended by the mark is not the clock", "[clock]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = activated(w, m);
    auto file = afterglow::decodeLicenseCache(*m.file->blob);
    REQUIRE(file);
    file->highWater = (*f)->claims()->exp + kHour; // this device saw it end
    m.file->blob = *afterglow::encodeLicenseCache(*file);
    w.api.down = true;
    m.clock.advance(-2 * kDay); // and its iat is ahead of this clock
    auto relaunched = m.format();
    (*relaunched)->load(w.ms);
    CHECK(relaunched->state() == S::Expired);
    CHECK_FALSE((*relaunched)->clockBehind());
}
