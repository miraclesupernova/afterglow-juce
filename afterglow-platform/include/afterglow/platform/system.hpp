/// @file system.hpp
/// The Clock and Entropy ports on the operating system.
#pragma once

#include <afterglow/ports.hpp>

namespace afterglow::platform {

/// The system's wall clock (which the user can set; clock_guard.hpp watches for that).
class SystemClock final : public Clock {
  public:
    std::int64_t nowUnixSeconds() const override;
};

/// The kernel's random source: arc4random_buf on macOS, getentropy on Linux, the system's
/// preferred generator (BCryptGenRandom) on Windows.
class SystemEntropy final : public Entropy {
  public:
    bool fill(std::uint8_t* out, std::size_t size) override;
};

} // namespace afterglow::platform
