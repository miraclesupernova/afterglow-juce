// A trial whose seat the seller removed plays on to its own end, offline and across launches,
// on the strength of its own signed token; and nothing else plays that way.
#include "afterglow/trial.hpp"
#include "machine.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using afterglow::decodeLicenseCache;
using afterglow::Outcome;
using afterglow::Snapshot;
using S = afterglow::LicenseState;
using namespace afterglow::test;

namespace {
/// A trial of days, a day in, that the server says isn't activated here any more.
struct Denied {
    World w;
    Machine& m = w.machine();
    std::unique_ptr<Format> f = m.format();
    std::int64_t end = 0;

    explicit Denied(std::int64_t days = 14, const std::string& code = "NOT_ACTIVATED") {
        w.api.trialSeconds = days * kDay;
        (*f)->load(w.ms);
        REQUIRE((*f)->startTrial({}, w.ms).kind == Outcome::Kind::Ok);
        end = (*f)->claims()->trialUntil;
        w.run(*f, kDay - kHour, kHour);
        w.api.license((*f)->licenseId()).code = code;
        REQUIRE((*f)->check(w.ms).kind == Outcome::Kind::Denied);
        w.api.down = true;
    }
    std::int64_t left() const { return end - w.server.nowUnixSeconds(); }
    std::unique_ptr<Format> relaunch() {
        auto g = m.format();
        (*g)->load(w.ms);
        return g;
    }
};

void forge(Format& f, S state) {
    const_cast<Snapshot&>(f->snapshot()).state = state; // as a tool that edits memory would
}
/// The claims too: a valid trial with a year to go.
void forgeTrial(Format& f, std::int64_t now) {
    forge(f, S::Trial);
    auto& claims = *const_cast<std::optional<afterglow::Claims>&>(f->claims());
    claims.valid = claims.trial = true;
    claims.code = "VALID";
    claims.exp = claims.trialUntil = now + 365 * kDay;
}
} // namespace

TEST_CASE("trial: denied its seat, it plays to its own end and not a tick longer", "[trial]") {
    // The second outlasts the 14 days its token would last offline: the trial's end counts.
    Denied t(GENERATE(14, 30));
    CHECK(t.f->state() == S::Trial);
    t.w.run(*t.f, t.left() - kHour, kHour);
    t.w.pass(t.left() - 1);
    (*t.f)->tick(t.w.ms);
    REQUIRE(t.f->state() == S::Trial);
    CHECK((*t.f)->nextTickUnix() <= t.end);
    t.w.pass(t.left());
    CHECK((*t.f)->tick(t.w.ms).transition.showNotice);
    CHECK(t.f->state() == S::Expired);
}

TEST_CASE("trial: denied its seat, its end needs no recheck", "[trial]") {
    Denied t;
    t.w.pass(t.left() - 10 * kMinute);
    auto g = t.relaunch();
    (*g)->tick(t.w.ms); // verified now: not again for an hour
    REQUIRE(g->state() == S::Trial);
    t.w.pass(t.left());
    (*g)->tick(t.w.ms);
    CHECK(g->state() == S::Expired);
}

TEST_CASE("trial: denied its seat, it goes on after a relaunch", "[trial]") {
    Denied t;
    t.w.pass(GENERATE(0, 2 * kHour, 5 * kDay)); // the denial's own token lasts an hour
    auto g = t.relaunch();
    CHECK(g->state() == S::Trial);
    t.w.run(*g, 2 * kHour);
    CHECK(g->state() == S::Trial);
    t.w.api.down = false; // the server says the same again
    REQUIRE((*g)->check(t.w.ms).code == "NOT_ACTIVATED");
    CHECK(g->state() == S::Trial);
    CHECK(t.relaunch()->state() == S::Trial);
    t.w.api.down = true;
    t.w.pass(t.left());
    (*g)->tick(t.w.ms);
    CHECK(g->state() == S::Expired);
    CHECK(t.relaunch()->state() != S::Trial);
}

TEST_CASE("trial: another format hears the denial from the file and goes on too", "[trial]") {
    Denied t;
    auto g = t.relaunch();
    REQUIRE(g->state() == S::Trial);
    t.w.api.down = false;
    t.w.pass(kMinute);
    (*t.f)->check(t.w.ms);
    t.w.api.down = true;
    t.w.run(*g, 3 * kHour);
    CHECK(g->state() == S::Trial);
    CHECK_FALSE(decodeLicenseCache(*t.m.file->blob)->trialToken.empty());
}

TEST_CASE("trial: revoked, a state forged back to it is caught within the hour", "[trial]") {
    const char* code = GENERATE("REVOKED", "SUSPENDED", "EXPIRED", "NOT_FOUND");
    Denied t(14, code);
    REQUIRE(t.f->state() != S::Trial);
    if (GENERATE(false, true)) {
        forgeTrial(*t.f, t.w.server.nowUnixSeconds());
    } else {
        forge(*t.f, S::Trial);
    }
    t.w.run(*t.f, afterglow::kRecheckMs / 1000);
    CHECK(t.f->state() == S::Expired);
    CHECK_FALSE(afterglow::allowsNewSession((*t.relaunch())->snapshot()));
}

TEST_CASE("trial: a denied licence that is no trial can't pass as one", "[trial]") {
    World w;
    w.api.addLicense("S");
    auto& m = w.machine();
    auto f = m.format();
    (*f)->load(w.ms);
    REQUIRE((*f)->activate("S", w.ms).kind == Outcome::Kind::Ok);
    w.api.license((*f)->licenseId()).code = "NOT_ACTIVATED";
    (*f)->check(w.ms);
    REQUIRE(f->state() == S::Unlicensed);
    w.api.down = true;
    forge(*f, S::Trial);
    w.run(*f, afterglow::kRecheckMs / 1000);
    CHECK(f->state() == S::Expired);
}

// The server signs "not activated" about any trial for any device that asks, with its end in it.
TEST_CASE("trial: a denial alone, or with another computer's trial, starts none", "[trial]") {
    Denied t;
    auto file = *decodeLicenseCache(*t.m.file->blob);
    REQUIRE_FALSE(file.trialToken.empty());
    SECTION("alone") {
        file.trialToken.clear();
    }
    SECTION("of the trial that was revoked, kept from before") {
        const std::string denial = file.token;
        const std::string kept = file.trialToken;
        t.w.api.down = false;
        t.w.api.license((*t.f)->licenseId()).code = "REVOKED";
        (*t.f)->check(t.w.ms);
        t.w.api.down = true;
        file = *decodeLicenseCache(*t.m.file->blob);
        CHECK(file.trialToken.empty());
        const auto config = t.w.api.config();
        const auto now = t.w.server.nowUnixSeconds();
        const afterglow::Expect want{file.licenseId, config.productId,       config.accountId,
                                     "test",         deviceIdFor(kMachineA), {}};
        REQUIRE(afterglow::verifySigned(kept, config.keys, want)->valid);
        CHECK(afterglow::heldTrialEnd(denial, kept, config.keys, now, want) == t.end);
        CHECK(afterglow::heldTrialEnd(file.token, kept, config.keys, now, want) == 0);
        file.trialToken = kept;
    }
    SECTION("with the denial again") {
        file.trialToken = file.token;
    }
    SECTION("with another computer's") {
        t.w.api.down = false;
        auto other = t.w.machine(kMachineB).format();
        (*other)->load(t.w.ms);
        REQUIRE((*other)->startTrial({}, t.w.ms).kind == Outcome::Kind::Ok);
        file.trialToken = (*other)->token();
        t.w.api.down = true;
    }
    t.m.file->blob = afterglow::encodeLicenseCache(file);
    CHECK_FALSE(afterglow::allowsNewSession((*t.relaunch())->snapshot()));
}

TEST_CASE("trial: denied its seat, a clock set back still ends it", "[trial][clock]") {
    Denied t;
    t.w.run(*t.f, 3 * kDay, kHour);
    t.m.clock.advance(-2 * kDay);
    SECTION("while it runs") {
        (*t.f)->tick(t.w.ms);
        CHECK(t.f->state() == S::Expired);
        CHECK((*t.f)->clockBehind());
    }
    SECTION("at a launch") {
        auto g = t.relaunch();
        CHECK(g->state() == S::Expired);
        CHECK((*g)->clockBehind());
    }
}

TEST_CASE("trial: activated again, or bought, the old trial token is gone", "[trial]") {
    Denied t;
    t.w.api.down = false;
    SECTION("the trial, started again") {
        t.w.api.license((*t.f)->licenseId()).code = "VALID";
        REQUIRE((*t.f)->startTrial({}, t.w.ms).kind == Outcome::Kind::Ok);
        CHECK((*t.f)->trialToken() == (*t.f)->token());
    }
    SECTION("a licence") {
        t.w.api.addLicense("S");
        REQUIRE((*t.f)->activate("S", t.w.ms).kind == Outcome::Kind::Ok);
        CHECK((*t.f)->trialToken().empty());
    }
    CHECK(decodeLicenseCache(*t.m.file->blob)->trialToken.empty());
}

// Starting one would put its token over the licence, here and in the file every format reads.
TEST_CASE("trial: never replaces a licence this computer has", "[trial]") {
    World w;
    const bool floating = GENERATE(false, true);
    auto& lic = w.api.addLicense("S", floating);
    auto& m = w.machine();
    auto f = m.format();
    (*f)->load(w.ms);
    auto other = m.format();
    (*other)->load(w.ms);
    REQUIRE((*other)->activate("S", w.ms).kind == Outcome::Kind::Ok);
    const std::string id((*other)->licenseId());
    SECTION("activated in another format, and this one hasn't looked since") {
        REQUIRE(f->state() == S::Unlicensed);
    }
    SECTION("ended") {
        lic.code = GENERATE("EXPIRED", "SUSPENDED", "REVOKED");
        (*other)->check(w.ms);
        w.pass(2 * kHour); // the denial's own token has run out
        (*f)->tick(w.ms);
    }
    SECTION("its seat given back") {
        if (!floating) {
            return;
        }
        REQUIRE((*other)->release(w.ms).kind == Outcome::Kind::Ok);
    }
    const auto out = (*f)->startTrial({}, w.ms);
    CHECK(out.kind == Outcome::Kind::Refused);
    CHECK(out.code == afterglow::outcome::kLicenseHeld);
    CHECK(w.api.calls("/trials") == 0);
    CHECK((*f)->licenseId() == id);
    CHECK(decodeLicenseCache(*m.file->blob)->licenseId == id);
}

TEST_CASE("trial: starts where the licence has no seat here any more", "[trial]") {
    World w;
    w.api.addLicense("S");
    auto& m = w.machine();
    auto f = m.format();
    (*f)->load(w.ms);
    REQUIRE((*f)->activate("S", w.ms).kind == Outcome::Kind::Ok);
    w.api.license((*f)->licenseId()).code = GENERATE("NOT_ACTIVATED", "NOT_FOUND");
    (*f)->check(w.ms);
    REQUIRE(f->state() == S::Unlicensed);
    CHECK((*f)->startTrial({}, w.ms).kind == Outcome::Kind::Ok);
    CHECK(f->state() == S::Trial);
}
