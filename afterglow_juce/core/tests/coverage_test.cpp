// What a licence unlocks (coverage.hpp): entitlements, and release coverage against the
// server's own rule (vectors/coverage.tsv, written by the server's tests).
#include "afterglow/coverage.hpp"
#include "afterglow/schedule.hpp"
#include "vectors.hpp"

#include <string>

using afterglow::Claims;
using afterglow::coversBuild;
using afterglow::hasEntitlement;
using afterglow::versionMajor;

namespace {
Claims valid(std::string ent) {
    Claims c;
    c.valid = true;
    c.code = "VALID";
    c.ent = std::move(ent);
    return c;
}
} // namespace

TEST_CASE("hasEntitlement: only an exact code of a valid licence", "[coverage]") {
    struct Case {
        const char* ent;
        bool valid;
        const char* code;
        bool want;
    };
    const Case cases[] = {
        {"stems", true, "stems", true},
        {"export.mp3 stems surround", true, "export.mp3", true}, // first
        {"export.mp3 stems surround", true, "stems", true},      // middle
        {"export.mp3 stems surround", true, "surround", true},   // last
        {"export.mp3 stems surround", true, "stem", false},      // a prefix
        {"export.mp3 stems surround", true, "tems", false},      // a suffix
        {"export.mp3 stems surround", true, "stems surround", false},
        {"stems", true, "STEMS", false}, // codes are lower case, matched exactly
        {"stems", true, "", false},
        {"", true, "", false},
        {"", true, "stems", false},
        {"stems", false, "stems", false}, // a denial unlocks nothing
    };
    for (const auto& c : cases) {
        INFO("ent [" << c.ent << "], valid " << c.valid << ", code [" << c.code << "]");
        Claims claims = valid(c.ent);
        claims.valid = c.valid;
        CHECK(hasEntitlement(claims, c.code, 0) == c.want);
        CHECK(afterglow::detail::listsEntitlement(claims, c.code) == c.want);
    }
}

TEST_CASE("coversBuild: the date and the major, each optional", "[coverage]") {
    struct Case {
        std::int64_t until;
        std::int64_t major;
        const char* version;
        std::int64_t released;
        bool want;
    };
    const Case cases[] = {
        {0, 0, "4.0.0", 2'000'000'000, true},              // no limits
        {0, 0, "not a version", 1, true},                  // nothing to check it against
        {1'790'000'000, 0, "1.0.0", 1'790'000'000, true},  // inclusive
        {1'790'000'000, 0, "1.0.0", 1'790'000'001, false}, // after
        {1'790'000'000, 0, "nonsense", 1'790'000'001, false},
        {0, 3, "3.1.4", 1, true},
        {0, 3, "4.0.0-beta.1", 1, false},
        {0, 3, "3.0", 1, true}, // a build's short version: 3.0.0
        {0, 3, "3", 1, true},
        {0, 3, "4", 1, false},
        {0, 3, "4.1", 1, false},
        {0, 3, "4.1-beta.2", 1, false},
        {0, 3, "3.x", 1, false}, // the server would refuse the version: not covered
        {1'790'000'000, 3, "3.0.0", 1'789'999'999, true},
    };
    for (const auto& c : cases) {
        INFO(c.until << " " << c.major << " " << c.version << " " << c.released);
        Claims claims = valid("");
        claims.updatesUntil = c.until;
        claims.maxMajor = c.major;
        CHECK(coversBuild(claims, c.version, c.released) == c.want);
    }
}

TEST_CASE("coverage.tsv: the SDK covers what the server covers", "[coverage]") {
    int covered = 0, notCovered = 0, invalid = 0;
    for (const auto& r : vectors::rows("coverage.tsv", 5)) {
        INFO("until " << r[0] << ", max major " << r[1] << ", version [" << r[2] << "], released "
                      << r[3]);
        Claims claims = valid("");
        claims.updatesUntil = std::stoll(r[0]);
        claims.maxMajor = std::stoll(r[1]);
        if (r[4] == "INVALID") {
            CHECK_FALSE(versionMajor(r[2]));
            ++invalid;
            continue;
        }
        REQUIRE(versionMajor(r[2]));
        const bool want = r[4] == "true";
        CHECK(coversBuild(claims, r[2], std::stoll(r[3])) == want);
        ++(want ? covered : notCovered);
    }
    CHECK(covered >= 8);
    CHECK(notCovered >= 5);
    CHECK(invalid >= 12);
}

TEST_CASE("wholeVersion: a build's short version gets its zeros", "[coverage]") {
    using afterglow::wholeVersion;
    const std::pair<const char*, const char*> cases[] = {
        {"1.2", "1.2.0"},
        {"2", "2.0.0"},
        {"1.2-beta.1", "1.2.0-beta.1"},
        {"3-rc.1", "3.0.0-rc.1"},
        {"1.2.3", "1.2.3"},
        {"1.2.3-beta", "1.2.3-beta"},
        {"1.2.3.4", "1.2.3.4"}, // not the SDK's to guess at: the server refuses it
        {"", ""},
        {"v1.2", "v1.2"},
        {"1.", "1."},
        {".1", ".1"},
        {"1.x", "1.x"},
        {"-beta", "-beta"},
    };
    for (const auto& [in, want] : cases) {
        INFO(in);
        CHECK(wholeVersion(in) == want);
    }
    // Every short version it completes is one the server's parser takes.
    for (const char* v : {"1.2", "2", "0.9", "10.20", "1.2-rc.1"}) {
        INFO(v);
        CHECK_FALSE(versionMajor(v));
        CHECK(versionMajor(wholeVersion(v)));
    }
    const std::string longest(62, '1');
    CHECK(wholeVersion(longest) == longest); // no room: left for the server to refuse
}

// An add-on paid by the month: the time in ent_until decides, whatever ent says.
TEST_CASE("hasEntitlement: a code with its own end stops at it", "[coverage]") {
    Claims claims = valid("midi stems");
    claims.entUntil = "stems=2000 surround=3000 broken= huge=1234567890123 word=12x4 bare";
    CHECK(hasEntitlement(claims, "midi", 5000));
    CHECK(hasEntitlement(claims, "stems", 1999));
    CHECK_FALSE(hasEntitlement(claims, "stems", 2000));
    CHECK(hasEntitlement(claims, "surround", 2999)); // an offline file's: not in ent
    CHECK_FALSE(hasEntitlement(claims, "surround", 3000));
    for (const char* code : {"broken", "huge", "word", "bare", "", "2000", "stems=2000"}) {
        INFO("code [" << code << "]");
        CHECK_FALSE(hasEntitlement(claims, code, 1));
    }

    Claims at = claims;
    CHECK(afterglow::settleEntitlements(at, 1000) == 2000);
    CHECK(at.ent == "midi stems surround");
    at = claims;
    CHECK(afterglow::settleEntitlements(at, 2000) == 3000);
    CHECK(at.ent == "midi surround");
    CHECK_FALSE(afterglow::detail::listsEntitlement(at, "stems"));
    at = claims;
    CHECK(afterglow::settleEntitlements(at, 3000) == afterglow::kNever);
    CHECK(at.ent == "midi");
    at = valid("");
    CHECK(afterglow::settleEntitlements(at, 1) == afterglow::kNever);
    CHECK(at.ent.empty());

    claims.valid = false;
    CHECK_FALSE(hasEntitlement(claims, "stems", 1));
}
