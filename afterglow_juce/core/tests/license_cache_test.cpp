// The licence file's text: round trips, the forward-compatibility rule, and refusals.
#include "afterglow/clock_guard.hpp"
#include "afterglow/license_cache.hpp"
#include "afterglow/token.hpp" // with clock_guard.hpp: the two share kMaxClockSkewSeconds

#include <catch2/catch_test_macros.hpp>

using afterglow::decodeLicenseCache;
using afterglow::encodeLicenseCache;
using afterglow::LicenseCache;

namespace {
const LicenseCache kFull{"lic_01jdq8m5x3t0b6s8m4w2c9v7ra",
                         "agdc_aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
                         "eyJh.eyJp.c2ln",
                         1795780800,
                         true,
                         "nonce-0123456789abcdef",
                         0,
                         false,
                         "x1Yb",
                         0,
                         "eyJh.eyJw.c2ln"};

std::string kFullText() {
    return "Afterglow license cache\nVersion: 1\nLicense: lic_01jdq8m5x3t0b6s8m4w2c9v7ra\n"
           "Credential: agdc_aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\nToken: eyJh.eyJp.c2ln\n"
           "High-Water: 1795780800\nFloating: yes\nOffline-Request: nonce-0123456789abcdef\n"
           "Content-Keys: x1Yb\nTrial-Token: eyJh.eyJw.c2ln\n";
}

bool same(const LicenseCache& a, const LicenseCache& b) {
    return a.licenseId == b.licenseId && a.credential == b.credential && a.token == b.token &&
           a.highWater == b.highWater && a.floating == b.floating &&
           a.offlineRequest == b.offlineRequest && a.contentKeys == b.contentKeys &&
           a.trialToken == b.trialToken;
}
} // namespace

TEST_CASE("cache: the documented text, both ways", "[cache]") {
    CHECK(encodeLicenseCache(kFull) == kFullText());
    const auto back = decodeLicenseCache(kFullText());
    REQUIRE(back);
    CHECK(same(*back, kFull));
}

TEST_CASE("cache: optional fields are left out and read back empty", "[cache]") {
    const LicenseCache tokenOnly{"", "", "eyJh.eyJp.c2ln", 0, false, ""};
    const auto text = encodeLicenseCache(tokenOnly);
    REQUIRE(text);
    CHECK(*text == "Afterglow license cache\nVersion: 1\nToken: eyJh.eyJp.c2ln\n");
    const auto back = decodeLicenseCache(*text);
    REQUIRE(back);
    CHECK(same(*back, tokenOnly));
}

TEST_CASE("cache: a pending offline request needs no token", "[cache]") {
    const LicenseCache pending{"", "", "", 0, false, "nonce-0123456789abcdef"};
    const auto text = encodeLicenseCache(pending);
    REQUIRE(text);
    CHECK(*text ==
          "Afterglow license cache\nVersion: 1\nOffline-Request: nonce-0123456789abcdef\n");
    const auto back = decodeLicenseCache(*text);
    REQUIRE(back);
    CHECK(same(*back, pending));
    CHECK_FALSE(encodeLicenseCache(LicenseCache{"lic_1", "agdc_x", "", 0, false, ""}));
}

TEST_CASE("cache: a newer SDK's keys are ignored, in any order, CRLF or not", "[cache]") {
    const auto back = decodeLicenseCache("Afterglow license cache\r\nToken: t.t.t\r\n"
                                         "Lease-Hint: 900\r\nVersion: 1\r\n");
    REQUIRE(back);
    CHECK(back->token == "t.t.t");
}

TEST_CASE("cache: what the SDK will not read", "[cache]") {
    const auto t = kFullText();
    CHECK_FALSE(decodeLicenseCache(""));
    CHECK_FALSE(decodeLicenseCache("Afterglow license cache\n"));
    CHECK_FALSE(decodeLicenseCache("afterglow license cache\nVersion: 1\nToken: t\n"));
    CHECK_FALSE(decodeLicenseCache("Afterglow license cache\nVersion: 2\nToken: t\n"));
    CHECK_FALSE(decodeLicenseCache("Afterglow license cache\nToken: t\n"));   // no version
    CHECK_FALSE(decodeLicenseCache("Afterglow license cache\nVersion: 1\n")); // no token
    CHECK_FALSE(decodeLicenseCache(t.substr(0, t.size() - 1)));               // cut off
    CHECK_FALSE(decodeLicenseCache(t + "Token: again\n"));                    // repeated
    CHECK_FALSE(decodeLicenseCache(t + "Note:x\n"));                          // no space
    CHECK_FALSE(decodeLicenseCache(t + "Note: \n"));                          // empty
    CHECK_FALSE(decodeLicenseCache(t + ": x\n"));                             // no key
    CHECK_FALSE(decodeLicenseCache(t + "Note: na\xc3\xafve\n"));              // non-ASCII
    CHECK_FALSE(decodeLicenseCache(t + "Note: a\tb\n"));                      // tab
    for (const char* floating : {"no", "Yes", "true", "1"}) {
        INFO(floating);
        CHECK_FALSE(decodeLicenseCache("Afterglow license cache\nVersion: 1\nToken: t\nFloating: " +
                                       std::string(floating) + "\n"));
    }
    for (const char* hw : {"-1", "01", "1e3", "x", "1234567890123456789"}) {
        INFO(hw);
        CHECK_FALSE(decodeLicenseCache(
            "Afterglow license cache\nVersion: 1\nToken: t\nHigh-Water: " + std::string(hw) +
            "\n"));
    }
    // A valid file, made too big by a key a newer SDK might write: only the size refuses it.
    const std::string padding =
        "Note: " + std::string(afterglow::kMaxLicenseCacheBytes, 'x') + "\n";
    CHECK(decodeLicenseCache(t + "Note: x\n"));
    CHECK_FALSE(decodeLicenseCache(t + padding));
}

TEST_CASE("cache: what the SDK will not write", "[cache]") {
    CHECK_FALSE(encodeLicenseCache(LicenseCache{"lic_1", "", "", 0, false, ""}));
    CHECK_FALSE(encodeLicenseCache(LicenseCache{"lic_1\nVersion: 2", "", "t", 0, false, ""}));
    CHECK_FALSE(encodeLicenseCache(LicenseCache{"", "agdc\r", "t", 0, false, ""}));
    CHECK_FALSE(encodeLicenseCache(LicenseCache{"", "", "t", -5, false, ""}));
}

TEST_CASE("cache: a borrow's end and a seat given back", "[cache]") {
    LicenseCache borrowed = kFull;
    borrowed.borrowedUntil = 1795867200;
    const auto text = encodeLicenseCache(borrowed);
    REQUIRE(text);
    CHECK(text->find("\nBorrowed-Until: 1795867200\n") != std::string::npos);
    CHECK(decodeLicenseCache(*text)->borrowedUntil == 1795867200);
    CHECK(text->find("Released") == std::string::npos);

    LicenseCache released{"lic_01jdq8m5x3t0b6s8m4w2c9v7ra",
                          "agdc_aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
                          "",
                          1795780800,
                          true,
                          ""};
    CHECK_FALSE(encodeLicenseCache(released)); // no token, and nothing says why
    released.released = true;
    const auto given = encodeLicenseCache(released);
    REQUIRE(given);
    CHECK(given->find("\nReleased: yes\n") != std::string::npos);
    const auto back = decodeLicenseCache(*given);
    REQUIRE(back);
    CHECK(back->released);
    CHECK(back->token.empty());

    CHECK_FALSE(decodeLicenseCache("Afterglow license cache\nVersion: 1\nLicense: lic_x\n"
                                   "Released: no\n"));
    CHECK_FALSE(decodeLicenseCache("Afterglow license cache\nVersion: 1\nToken: t\n"
                                   "Borrowed-Until: -5\n"));
}
