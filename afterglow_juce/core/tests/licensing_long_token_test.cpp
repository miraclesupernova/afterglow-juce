// A token that lasts for years: the server may answer with one so that plugins keep working
// if the service is ever wound down. The plugin needs nothing new for it: it trusts the
// token's own end, so it stays licensed for years with the server gone, across relaunches,
// and still ends when the token does.
#include "afterglow/licensing.hpp"
#include "machine.hpp"

#include <catch2/catch_test_macros.hpp>
#include <stdexcept>

using afterglow::Outcome;
using S = afterglow::LicenseState;
using namespace afterglow::test;

namespace {
constexpr std::int64_t kYear = 365 * kDay;
constexpr std::int64_t kFar = kStart + 20 * kYear;

// Every valid answer's token ends at kFar, as the server's would; a floating seat's lease too.
void answerWithLongTokens(World& w) {
    w.api.tamper = [&w](std::string& body) {
        if (body.find("\"token\":\"") == std::string::npos) {
            return;
        }
        const auto now = w.server.nowUnixSeconds();
        const std::string far = std::to_string(kFar);
        for (const std::int64_t usual : {kGrace, std::int64_t{900}}) {
            const std::string end = std::to_string(now + usual);
            try {
                w.api.resign(body, "\"exp\":" + end, "\"exp\":" + far);
            } catch (const std::invalid_argument&) {
                continue; // a refusal, or the other kind of seat: left as it is
            }
            try {
                w.api.resign(body, "\"lease_until\":" + end, "\"lease_until\":" + far);
            } catch (const std::invalid_argument&) { // no lease: a seat on one computer
            }
            return;
        }
    };
}
} // namespace

TEST_CASE("long token: licensed for years with the server gone", "[long-token]") {
    World w;
    w.api.addLicense("SERIAL-1");
    answerWithLongTokens(w);
    auto& m = w.machine();
    auto f = m.format();
    (*f)->load(w.ms);
    REQUIRE((*f)->activate("SERIAL-1", w.ms).kind == Outcome::Kind::Ok);
    REQUIRE(f->state() == S::Licensed);
    REQUIRE((*f)->claims()->exp == kFar);

    w.api.down = true; // for good
    w.run(*f, kGrace + kDay, kHour);
    CHECK(f->state() != S::Expired); // past the usual 14 days
    w.run(*f, 5 * kYear, kDay);
    CHECK(f->state() != S::Expired);
    CHECK(f->state() != S::Unlicensed);

    // The computer restarts years later: the stored token is still good.
    auto relaunched = m.format();
    (*relaunched)->load(w.ms);
    CHECK(relaunched->state() != S::Expired);
    CHECK(relaunched->state() != S::Unlicensed);
    w.run(*relaunched, 14 * kYear, 7 * kDay);
    CHECK(relaunched->state() != S::Expired);

    // The token's end is still an end.
    w.run(*relaunched, kYear + kDay, kDay);
    CHECK(relaunched->state() == S::Expired);
}

TEST_CASE("long token: a floating seat is kept for years with the server gone", "[long-token]") {
    World w;
    w.api.addLicense("FLOAT-1", true);
    answerWithLongTokens(w);
    auto& m = w.machine();
    auto f = m.format();
    (*f)->load(w.ms);
    REQUIRE((*f)->activate("FLOAT-1", w.ms).kind == Outcome::Kind::Ok);
    REQUIRE(f->state() == S::FloatingLeased);
    REQUIRE((*f)->claims()->exp == kFar);
    REQUIRE((*f)->claims()->leaseUntil == kFar);

    w.api.down = true;
    w.run(*f, 5 * kYear, kDay);
    CHECK(f->state() == S::FloatingLeased);
    auto relaunched = m.format();
    (*relaunched)->load(w.ms);
    w.run(*relaunched, kYear, kDay);
    CHECK(relaunched->state() == S::FloatingLeased);
}

TEST_CASE("long token: a refusal is still an hour's refusal", "[long-token]") {
    World w;
    w.api.addLicense("SERIAL-1");
    answerWithLongTokens(w);
    auto f = w.machine().format();
    (*f)->load(w.ms);
    REQUIRE((*f)->activate("SERIAL-1", w.ms).kind == Outcome::Kind::Ok);
    w.api.license((*f)->licenseId()).code = "REVOKED";
    const Outcome out = (*f)->check(w.ms);
    CHECK(out.kind == Outcome::Kind::Denied);
    CHECK(f->state() == S::Revoked);
}
