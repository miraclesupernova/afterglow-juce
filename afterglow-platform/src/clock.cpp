/// @file clock.cpp
/// The wall clock, the same on every system (system_clock counts from the Unix epoch on all
/// of them, and C++20 makes that a rule).
#include "afterglow/platform/system.hpp"

#include <chrono>

namespace afterglow::platform {

std::int64_t SystemClock::nowUnixSeconds() const {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

} // namespace afterglow::platform
