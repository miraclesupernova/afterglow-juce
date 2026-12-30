// Every public header of the core and the platform adapters after the macros of X11's and
// Windows' own headers: this file doesn't build if one of them uses such a name. The build lists
// the headers, so a new one is checked too.
// clang-format off: the order is the test
#include <catch2/catch_test_macros.hpp>
#include <limits>

#include "system_macros.hpp"

#include "afterglow_public_headers.inc"
// clang-format on

TEST_CASE("public names are no macros of X11's or Windows'", "[public]") {
    CHECK(afterglow::parseSerial("SERIAL-1").error == afterglow::SerialError::NoError);
    CHECK(afterglow::kNever == (std::numeric_limits<std::int64_t>::max)());
}
