/// @file system_posix.cpp
/// The wall clock and the kernel's random bytes.
#include "afterglow/platform/system.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <unistd.h>
#if defined(__linux__)
#include <sys/random.h>
#endif

namespace afterglow::platform {

std::int64_t SystemClock::nowUnixSeconds() const {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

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

} // namespace afterglow::platform
