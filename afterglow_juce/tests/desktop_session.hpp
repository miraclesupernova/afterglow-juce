/// @file desktop_session.hpp
/// For tests that need a desktop session: a window that gets the mouse and the keyboard focus.
/// A build machine without one can't run them, so they skip there, and say why. A release is
/// tested at a real desktop, where a skip would be a test nobody ran: with
/// AFTERGLOW_SDK_DESKTOP_REQUIRED=1 in the environment each such skip is a failure instead.
#pragma once

#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <string_view>

namespace afterglow::test {

/// Whether AFTERGLOW_SDK_DESKTOP_REQUIRED's value asks for a desktop: anything but unset,
/// empty or "0".
inline bool desktopRequired(const char* value) noexcept {
    return value != nullptr && value[0] != '\0' && std::string_view(value) != "0";
}

/// Ends a test this session can't run: skipped, or failed when a desktop is required.
inline void needsDesktop(const char* why) {
    if (desktopRequired(std::getenv("AFTERGLOW_SDK_DESKTOP_REQUIRED"))) {
        FAIL("AFTERGLOW_SDK_DESKTOP_REQUIRED is set, and " << why);
    }
    SKIP(why);
}

} // namespace afterglow::test
