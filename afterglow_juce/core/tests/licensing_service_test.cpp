// Answers that say nothing about the licence: a rate limit, a server that can't answer. They
// never cost a licence in hand, and the outcome says which it was.
#include "afterglow/licensing.hpp"
#include "machine.hpp"

#include <catch2/catch_test_macros.hpp>

using afterglow::Outcome;
using S = afterglow::LicenseState;
using namespace afterglow::test;

namespace {
std::unique_ptr<Format> licensed(World& w, Machine& m) {
    auto f = m.format();
    (*f)->load(w.ms);
    REQUIRE((*f)->activate("SERIAL-1", w.ms).kind == Outcome::Kind::Ok);
    REQUIRE(f->state() == S::Licensed);
    return f;
}
} // namespace

TEST_CASE("service: a rate limit refuses an activation by name, and changes nothing",
          "[licensing][service]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto f = w.machine().format();
    (*f)->load(w.ms);
    w.api.rateLimited = true;
    Outcome out = (*f)->activate("SERIAL-1", w.ms);
    CHECK(out.kind == Outcome::Kind::Unreachable);
    CHECK(out.code == "RATE_LIMITED");
    CHECK(f->state() == S::Unlicensed);
    out = (*f)->startTrial("", w.ms);
    CHECK(out.kind == Outcome::Kind::Unreachable);
    CHECK(out.code == "RATE_LIMITED");
    out = (*f)->beginAccountSignIn(w.ms);
    CHECK(out.kind == Outcome::Kind::Unreachable);
    CHECK(out.code == "RATE_LIMITED");
    CHECK_FALSE((*f)->accountSignIn());

    w.api.rateLimited = false; // a minute later it works
    CHECK((*f)->activate("SERIAL-1", w.ms).kind == Outcome::Kind::Ok);
    CHECK(f->state() == S::Licensed);
}

TEST_CASE("service: a rate limit on the daily check is no verdict on the licence",
          "[licensing][service]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = licensed(w, m);
    w.api.rateLimited = true;
    const Outcome asked = (*f)->check(w.ms);
    CHECK(asked.kind == Outcome::Kind::Unreachable);
    CHECK(asked.code == "RATE_LIMITED");
    CHECK(f->state() == S::Licensed);

    // Limited for days: the licence goes on as it would offline, and is never taken away.
    w.run(*f, 3 * kDay, kHour);
    CHECK(f->state() == S::GracePeriod);
    CHECK_FALSE((*f)->licenseId().empty());
    CHECK(w.api.calls("/validate") > 2); // it kept asking, backing off

    w.api.rateLimited = false;
    w.run(*f, kDay, kHour);
    CHECK(f->state() == S::Licensed);
}

TEST_CASE("service: a sign-in's polls wait out a rate limit", "[licensing][service]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto f = w.machine().format();
    (*f)->load(w.ms);
    REQUIRE((*f)->beginAccountSignIn(w.ms).kind == Outcome::Kind::Waiting);
    const std::string code = (*f)->accountSignIn()->userCode;
    w.api.rateLimited = true;
    w.pass(10);
    const Outcome limited = (*f)->tick(w.ms);
    CHECK(limited.kind == Outcome::Kind::Unreachable);
    CHECK(limited.code == "RATE_LIMITED");
    CHECK((*f)->accountSignIn()); // still waiting: the code was not thrown away
    w.api.rateLimited = false;
    w.api.approveGrant(code, "SERIAL-1");
    w.pass(10);
    CHECK((*f)->tick(w.ms).kind == Outcome::Kind::Ok);
    CHECK(f->state() == S::Licensed);
}

TEST_CASE("service: a server that can't answer says so, and costs no licence",
          "[licensing][service]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = licensed(w, m);
    w.api.unavailable = true;
    const Outcome asked = (*f)->check(w.ms);
    CHECK(asked.kind == Outcome::Kind::Unreachable);
    CHECK(asked.code == "UNAVAILABLE");
    CHECK(f->state() == S::Licensed);
    auto other = w.machine(kMachineB).format();
    (*other)->load(w.ms);
    CHECK((*other)->activate("SERIAL-1", w.ms).kind == Outcome::Kind::Unreachable);
    CHECK(other->state() == S::Unlicensed);
}

// A merchant revokes the publishable key a shipped build carries: the server then refuses
// every call that build makes. That is about the build, not the licence.
TEST_CASE("service: a revoked key costs no licence, and is said once", "[licensing][service]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = licensed(w, m);
    CHECK((*f)->serviceProblem().empty());
    w.api.keyRevoked = true;
    Outcome asked = (*f)->check(w.ms);
    CHECK(asked.kind == Outcome::Kind::Unreachable);
    CHECK(asked.code == "INVALID_API_KEY");
    CHECK(asked.transition.showNotice); // the first time, with a licence in hand
    CHECK(f->state() == S::Licensed);
    CHECK((*f)->serviceProblem() == "INVALID_API_KEY");
    asked = (*f)->check(w.ms);
    CHECK(asked.code == "INVALID_API_KEY");
    CHECK_FALSE(asked.transition.showNotice); // once

    // It runs on as it does offline, to the end of its token, and no further.
    w.run(*f, 3 * kDay, kHour);
    CHECK(f->state() == S::GracePeriod);
    CHECK_FALSE((*f)->licenseId().empty());
    CHECK((*f)->serviceProblem() == "INVALID_API_KEY");

    w.api.keyRevoked = false; // the key is back (or the build replaced): nothing to say
    w.run(*f, kDay, kHour);
    CHECK(f->state() == S::Licensed);
    CHECK((*f)->serviceProblem().empty());
}

TEST_CASE("service: a revoked key refuses a new activation by name", "[licensing][service]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto f = w.machine().format();
    (*f)->load(w.ms);
    w.api.keyRevoked = true;
    for (const Outcome& out : {(*f)->activate("SERIAL-1", w.ms), (*f)->startTrial("", w.ms),
                               (*f)->beginAccountSignIn(w.ms)}) {
        CHECK(out.kind == Outcome::Kind::Unreachable);
        CHECK(out.code == "INVALID_API_KEY");
        CHECK_FALSE(out.transition.showNotice); // the answer is on screen; no licence changed
    }
    CHECK(f->state() == S::Unlicensed);
    CHECK((*f)->serviceProblem() == "INVALID_API_KEY");
    w.api.keyRevoked = false;
    CHECK((*f)->activate("SERIAL-1", w.ms).kind == Outcome::Kind::Ok);
    CHECK((*f)->serviceProblem().empty());
}

// The server serves a suspended account's sold licences, and nothing new.
TEST_CASE("service: a suspended account's sold licences go on working", "[licensing][service]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = licensed(w, m);
    w.api.suspended = true;
    CHECK((*f)->check(w.ms).kind == Outcome::Kind::Ok);
    auto other = w.machine(kMachineB).format();
    (*other)->load(w.ms);
    const Outcome out = (*other)->activate("SERIAL-1", w.ms);
    CHECK(out.kind == Outcome::Kind::Unreachable);
    CHECK(out.code == "UNAVAILABLE");
}

TEST_CASE("trial: a mistyped email is refused before it is sent", "[licensing][trial]") {
    World w;
    auto f = w.machine().format();
    (*f)->load(w.ms);
    for (const char* typo : {"mira@example", "mira.example.com", "@example.com", "mira@",
                             "mira @example.com", "mira@example.com."}) {
        INFO(typo);
        const Outcome out = (*f)->startTrial(typo, w.ms);
        CHECK(out.kind == Outcome::Kind::Refused);
        CHECK(out.code == "EMAIL_INVALID");
    }
    CHECK(w.api.calls("/trials") == 0);
    CHECK(f->state() == S::Unlicensed);

    // The server has the last word: an address that looks right here and it refuses.
    const Outcome out = (*f)->startTrial("mira..k@example.com", w.ms);
    CHECK(out.kind == Outcome::Kind::Refused);
    CHECK(out.code == "EMAIL_INVALID");
    CHECK(w.api.calls("/trials") == 1);
    CHECK(f->state() == S::Unlicensed);

    CHECK((*f)->startTrial("mira@example.com", w.ms).kind == Outcome::Kind::Ok);
    CHECK(f->state() == S::Trial);
}

// The server ignores spaces around an address; a seller's own screen may pass its field as it is.
TEST_CASE("trial: spaces around an email are not a typo", "[licensing][trial]") {
    for (const char* typed :
         {" mira@example.com", "mira@example.com ", "\tmira@example.com\r\n", "   "}) {
        INFO('"' << typed << '"');
        World w;
        auto f = w.machine().format();
        (*f)->load(w.ms);
        CHECK((*f)->startTrial(typed, w.ms).kind == Outcome::Kind::Ok);
        CHECK(f->state() == S::Trial);
    }
}

TEST_CASE("trial: no email is still a trial", "[licensing][trial]") {
    World w;
    auto f = w.machine().format();
    (*f)->load(w.ms);
    CHECK((*f)->startTrial("", w.ms).kind == Outcome::Kind::Ok);
    CHECK(f->state() == S::Trial);
}

// A paste of the wrong thing (a whole email, a licence file's text) is far longer than any
// serial. The server refuses such a request as a whole; the customer is told about the serial.
TEST_CASE("activate: a serial too long to be one is refused before it is sent",
          "[licensing][serial]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto f = w.machine().format();
    (*f)->load(w.ms);
    const Outcome out = (*f)->activate(std::string(afterglow::kMaxSerialCharacters + 1, 'A'), w.ms);
    CHECK(out.kind == Outcome::Kind::Refused);
    CHECK(out.code == "SERIAL_MALFORMED");
    CHECK(w.api.calls("/activations") == 0);
    CHECK(f->state() == S::Unlicensed);
    // The longest the server reads is sent, and it answers.
    const Outcome longest = (*f)->activate(std::string(afterglow::kMaxSerialCharacters, 'A'), w.ms);
    CHECK(longest.kind != Outcome::Kind::Ok);
    CHECK(longest.code != "INVALID_REQUEST");
    CHECK(w.api.calls("/activations") == 1);
    // Characters, not bytes, as the server counts them.
    std::string accented;
    for (std::size_t i = 0; i < afterglow::kMaxSerialCharacters; ++i) {
        accented += "\xC3\xA9";
    }
    (void)(*f)->activate(accented, w.ms);
    CHECK(w.api.calls("/activations") == 2);
}
