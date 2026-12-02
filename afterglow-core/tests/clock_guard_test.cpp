// Clock rollback detection tests, plus agreement with the server's clock skew.
#include "afterglow/clock_guard.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <fstream>
#include <string>

using afterglow::advanceHighWater;
using afterglow::checkClock;
using afterglow::ClockCheck;
using afterglow::kMaxClockSkewSeconds;

namespace {
constexpr std::int64_t kMark = 1'795'780'800; // 2026-11-27T12:00:00Z
} // namespace

TEST_CASE("a clock behind the high-water mark by more than the skew is a rollback", "[clock]") {
    CHECK(checkClock(kMark, kMark, 0) == ClockCheck::Ok);
    CHECK(checkClock(kMark - kMaxClockSkewSeconds, kMark, 0) == ClockCheck::Ok);
    CHECK(checkClock(kMark - kMaxClockSkewSeconds - 1, kMark, 0) == ClockCheck::RolledBack);
    CHECK(checkClock(kMark + 86'400, kMark, 0) == ClockCheck::Ok);
}

TEST_CASE("a clock behind the token's issue time is a rollback", "[clock]") {
    CHECK(checkClock(kMark - kMaxClockSkewSeconds, 0, kMark) == ClockCheck::Ok);
    CHECK(checkClock(kMark - kMaxClockSkewSeconds - 1, 0, kMark) == ClockCheck::RolledBack);
    // The review's attack: a 14-day token, the clock set back a year.
    CHECK(checkClock(kMark - 365 * 86'400, kMark, kMark) == ClockCheck::RolledBack);
}

TEST_CASE("unknown marks are not a rollback", "[clock]") {
    CHECK(checkClock(1, 0, 0) == ClockCheck::Ok);
}

TEST_CASE("the high-water mark never moves backwards", "[clock]") {
    CHECK(advanceHighWater(kMark, kMark + 1) == kMark + 1);
    CHECK(advanceHighWater(kMark, kMark - 100) == kMark);
    CHECK(advanceHighWater(0, kMark) == kMark);
}

// The server accepts iat up to the same skew ahead; the token vectors carry its value.
TEST_CASE("the skew matches the server's", "[clock][vectors]") {
    std::ifstream in(std::string(AFTERGLOW_VECTORS_DIR) + "/tokens.tsv");
    REQUIRE(in.good());
    const std::string key = "# max_clock_skew_seconds\t";
    std::string line;
    std::int64_t goSkew = -1;
    while (std::getline(in, line)) {
        if (line.rfind(key, 0) == 0) {
            goSkew = std::stoll(line.substr(key.size()));
        }
    }
    CHECK(goSkew == kMaxClockSkewSeconds);
}
