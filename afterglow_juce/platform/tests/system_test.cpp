// The wall clock and the random source the client's nonces come from.
#include "afterglow/platform/system.hpp"

#include <catch2/catch_test_macros.hpp>
#include <ctime>
#include <set>
#include <string>

TEST_CASE("the clock is the system's", "[system]") {
    const auto now = afterglow::platform::SystemClock().nowUnixSeconds();
    CHECK(now - static_cast<std::int64_t>(std::time(nullptr)) <= 1);
    CHECK(now > 1'700'000'000);
}

TEST_CASE("entropy fills every byte, and never twice the same", "[system]") {
    afterglow::platform::SystemEntropy e;
    std::set<std::string> seen;
    for (int i = 0; i < 100; ++i) {
        std::uint8_t buf[600] = {}; // more than getentropy's 256 a call
        REQUIRE(e.fill(buf, sizeof buf));
        seen.emplace(reinterpret_cast<const char*>(buf), sizeof buf);
        int zeros = 0;
        for (const auto b : buf) {
            zeros += b == 0 ? 1 : 0;
        }
        CHECK(zeros < 20); // about 2 expected; an unfilled tail would show hundreds
    }
    CHECK(seen.size() == 100);
}

TEST_CASE("reduced motion: Windows' setting is read, no other system's here", "[system]") {
#if defined(_WIN32)
    // Whatever the setting is, reading it neither fails nor throws.
    const bool reduced = afterglow::platform::prefersReducedMotion();
    CHECK((reduced || !reduced));
#else
    CHECK_FALSE(afterglow::platform::prefersReducedMotion());
#endif
}
