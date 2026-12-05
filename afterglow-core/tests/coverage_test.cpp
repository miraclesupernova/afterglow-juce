// What a licence unlocks (coverage.hpp): entitlements, and release coverage against the
// server's own rule (vectors/coverage.tsv, written by the server's tests).
#include "afterglow/coverage.hpp"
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
        CHECK(hasEntitlement(claims, c.code) == c.want);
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
        {0, 3, "3.0", 1, false}, // the server would refuse the version: not covered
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
