/// @file system_posix.cpp
/// The kernel's random bytes on macOS and Linux. Neither asks for less motion here: macOS's
/// setting is read with AppKit, in the JUCE module.
#include "afterglow/platform/system.hpp"

#include <algorithm>
#include <cstdlib>
#include <unistd.h>
#if defined(__linux__)
#include <sys/random.h>
#endif

namespace afterglow::platform {

bool SystemEntropy::fill(std::uint8_t* out, std::size_t size) {
#if defined(__APPLE__)
    ::arc4random_buf(out, size); // cannot fail
    return true;
#else
    // getentropy gives at most 256 bytes a call, and blocks only until the pool is seeded.
    for (std::size_t done = 0; done < size;) {
        const std::size_t n = std::min<std::size_t>(size - done, 256);
        if (::getentropy(out + done, n) != 0) {
            return false;
        }
        done += n;
    }
    return true;
#endif
}

bool prefersReducedMotion() noexcept {
    return false;
}

} // namespace afterglow::platform
