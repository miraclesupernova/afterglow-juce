// Clock rollback detection tests, plus agreement with the server's clock skew.
#include "afterglow/clock_guard.hpp"

#include <algorithm>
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

TEST_CASE("the pace floor follows the monotonic clock, never ahead of an honest wall clock",
          "[clock]") {
    struct Step {
        const char* what;
        std::int64_t wall;   // seconds after kMark
        std::int64_t monoMs; // the monotonic clock
        std::int64_t floor;  // seconds after kMark; -kMark for "none yet"
    };
    const Step steps[] = {
        {"the first reading only starts the reference", 0, 5'000, -kMark},
        {"in step", 60, 65'000, 60},
        {"in step, the monotonic clock a little ahead of whole seconds", 120, 125'999, 120},
        {"asleep: the wall clock moved on alone", 36'120, 126'000, 36'120},
        {"stopped: the floor moves on without it", 36'120, 1'326'000, 37'320 - 12},
        {"still stopped, an hour on", 36'120, 4'926'000, 40'920 - 48},
        {"set right again: in step from here", 40'920, 4'926'000, 40'920},
        {"a monotonic counter that restarted starts a new reference", 40'980, 1'000, -kMark},
        {"in step after it", 41'040, 61'000, 41'040},
    };
    afterglow::ClockPace pace;
    for (const auto& s : steps) {
        INFO(s.what);
        CHECK(afterglow::paceFloor(pace, kMark + s.wall, s.monoMs) == kMark + s.floor);
    }
    pace.reset();
    CHECK(afterglow::paceFloor(pace, kMark, 0) == 0); // forgotten: a new reference
}

TEST_CASE("the pace floor never adds up rounding over a long session", "[clock]") {
    afterglow::ClockPace pace;
    std::int64_t monoMs = 777; // a counter not on a whole second
    afterglow::paceFloor(pace, kMark, monoMs);
    std::int64_t ahead = 0; // the most the floor was ever ahead of the wall clock
    for (std::int64_t ms = 1; ms <= 30LL * 86'400'000; ms += 59'999) { // just short of a minute
        const std::int64_t wall = kMark + (777 + ms) / 1000;
        ahead = std::max(ahead, afterglow::paceFloor(pace, wall, monoMs + ms) - wall);
    }
    CHECK(ahead == 0);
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
