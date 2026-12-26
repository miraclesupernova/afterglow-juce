// The token in hand verified again while the plugin runs. A test reaches into the object's
// memory, as a tool that edits a running plugin would: the claims, the state or the token no
// longer say what the server signed, and the next recheck goes by the signature.
#include "afterglow/licensing.hpp"
#include "machine.hpp"

#include <catch2/catch_test_macros.hpp>

using afterglow::Claims;
using afterglow::kRecheckMs;
using afterglow::Outcome;
using afterglow::Snapshot;
using S = afterglow::LicenseState;
using namespace afterglow::test;

namespace {
constexpr std::int64_t kRecheckSeconds = kRecheckMs / 1000;

std::unique_ptr<Format> activated(World& w, Machine& m, const char* serial = "SERIAL-1") {
    auto f = m.format();
    (*f)->load(w.ms);
    REQUIRE((*f)->activate(serial, w.ms).kind == Outcome::Kind::Ok);
    (*f)->tick(w.ms); // the first recheck: the next is kRecheckMs on
    return f;
}

// The members are not const, only the accessors are: writing through them is well defined.
void forgeState(Format& f, S state) {
    const_cast<Snapshot&>(f->snapshot()).state = state;
}
void forgeEnd(Format& f, std::int64_t exp) {
    auto& claims = *const_cast<std::optional<Claims>&>(f->claims());
    claims.exp = exp;
    claims.leaseUntil = claims.leaseUntil == 0 ? 0 : exp;
}
void forgeToken(Format& f, std::string token) {
    const_cast<std::string&>(f->token()) = std::move(token);
}
} // namespace

TEST_CASE("recheck: an honest licence runs offline to its end as before", "[recheck]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto f = activated(w, w.machine());
    const auto end = (*f)->claims()->exp;
    w.api.down = true;
    w.run(*f, end - w.server.nowUnixSeconds() - kHour, kHour);
    CHECK(f->state() == S::GracePeriod);
    CHECK((*f)->claims()->exp == end);
    w.run(*f, kHour, kHour);
    CHECK(f->state() == S::Expired);
}

TEST_CASE("recheck: an end changed in memory is put right, and doesn't last", "[recheck]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto f = activated(w, w.machine());
    const auto end = (*f)->claims()->exp;
    w.api.down = true;

    forgeEnd(*f, end + 365 * kDay);
    w.run(*f, kRecheckSeconds - kMinute);
    CHECK((*f)->claims()->exp > end); // not due yet
    w.run(*f, kMinute);
    CHECK((*f)->claims()->exp == end);
    CHECK(f->state() == S::Licensed); // its token is good: nothing changed for the customer

    // Changed again at the last moment, it plays an hour more, not a year.
    w.run(*f, end - w.server.nowUnixSeconds() - kMinute, kMinute);
    forgeEnd(*f, end + 365 * kDay);
    w.run(*f, kRecheckSeconds + kMinute);
    CHECK(f->state() == S::Expired);
}

TEST_CASE("recheck: a state no token vouches for ends at the next tick", "[recheck]") {
    World w;
    auto& m = w.machine();
    auto f = m.format();
    (*f)->load(w.ms);
    REQUIRE(f->state() == S::Unlicensed);
    forgeState(*f, S::Licensed);
    const Outcome out = (*f)->tick(w.ms);
    CHECK(f->state() == S::Expired);
    CHECK(out.transition.showNotice);
}

TEST_CASE("recheck: a denial in hand doesn't vouch for a licensed state", "[recheck]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto f = activated(w, w.machine());
    w.run(*f, kRecheckSeconds / 2);
    w.api.license((*f)->licenseId()).code = "REVOKED";
    (*f)->check(w.ms);
    REQUIRE(f->state() == S::Revoked);
    w.api.down = true;
    forgeState(*f, S::Licensed);
    w.run(*f, kRecheckSeconds / 2); // the denial's own hour isn't over: its token verifies
    CHECK(f->state() == S::Expired);
}

TEST_CASE("recheck: another computer's token doesn't pass, and a session that plays goes on",
          "[recheck]") {
    World w;
    w.api.addLicense("SERIAL-1");
    w.api.addLicense("SERIAL-2");
    auto f = activated(w, w.machine());
    auto other = activated(w, w.machine(kMachineB), "SERIAL-2");
    const auto playing = afterglow::startSession((*f)->snapshot());
    REQUIRE(afterglow::sessionAudioEnabled(playing));
    w.api.down = true;

    forgeToken(*f, (*other)->token()); // signed and current, for another computer and licence
    w.run(*f, kRecheckSeconds);
    CHECK(f->state() == S::Expired);
    CHECK_FALSE(
        afterglow::sessionAudioEnabled(afterglow::startSession((*f)->snapshot()))); // a new one
    // The one that plays keeps its audio, stopped or not.
    for (const bool transport : {true, false}) {
        const auto on = afterglow::refreshSession(playing, (*f)->snapshot(), {w.ms, transport});
        CHECK(afterglow::sessionAudioEnabled(on));
    }

    // The server's fresh answer restores a licence that is good, with no click.
    w.api.down = false;
    w.run(*f, kHour);
    CHECK(f->state() == S::Licensed);
}

TEST_CASE("recheck: online, a token that went bad is replaced in the same tick", "[recheck]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto f = activated(w, w.machine());
    w.run(*f, kRecheckSeconds / 2);
    (*f)->check(w.ms); // a recent answer: nothing but the recheck calls for another now
    const int calls = w.api.calls("/validate");
    forgeToken(*f, "not a token");
    w.run(*f, kRecheckSeconds / 2);
    CHECK(f->state() == S::Licensed);
    CHECK((*f)->token() != "not a token");
    CHECK(w.api.calls("/validate") == calls + 1);
}

TEST_CASE("recheck: a floating seat no token vouches for is a lost lease", "[recheck]") {
    World w;
    w.api.addLicense("FLOAT-1", true);
    auto f = activated(w, w.machine(), "FLOAT-1");
    REQUIRE(f->state() == S::FloatingLeased);
    w.api.down = true;
    forgeToken(*f, {});
    forgeEnd(*f, w.server.nowUnixSeconds() + kDay);
    w.run(*f, kRecheckSeconds - kMinute);
    CHECK(f->state() == S::FloatingLeased); // nothing else noticed
    w.run(*f, kMinute);
    CHECK(f->state() == S::FloatingLeaseLost); // its two hours for a playing session follow
}

// The state machine keeps a trial the server says isn't activated until the next launch; the
// recheck doesn't decide otherwise.
TEST_CASE("recheck: a trial's denial stays the state machine's to judge", "[recheck]") {
    World w;
    auto& m = w.machine();
    auto f = m.format();
    (*f)->load(w.ms);
    REQUIRE((*f)->startTrial({}, w.ms).kind == Outcome::Kind::Ok);
    w.api.license((*f)->licenseId()).code = "NOT_ACTIVATED";
    REQUIRE((*f)->check(w.ms).kind == Outcome::Kind::Denied);
    REQUIRE(f->state() == S::Trial);
    w.run(*f, 3 * kHour);
    CHECK(f->state() == S::Trial);
}
