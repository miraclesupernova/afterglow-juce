/// @file system_windows.cpp
/// The system's random bytes on Windows, and its animation setting.
#include "afterglow/platform/system.hpp"
#include "windows_io.hpp"

#include <algorithm>
#include <bcrypt.h>

namespace afterglow::platform {

bool SystemEntropy::fill(std::uint8_t* out, std::size_t size) {
    // The system-preferred generator needs no algorithm handle (Windows 7 and later). ULONG is
    // 32 bits, so a huge request goes in parts.
    for (std::size_t done = 0; done < size;) {
        const std::size_t n = std::min<std::size_t>(size - done, std::size_t{1} << 20);
        const NTSTATUS status = ::BCryptGenRandom(nullptr, out + done, static_cast<ULONG>(n),
                                                  BCRYPT_USE_SYSTEM_PREFERRED_RNG);
        if (!BCRYPT_SUCCESS(status)) {
            return false;
        }
        done += n;
    }
    return true;
}

bool prefersReducedMotion() noexcept {
    BOOL animate = TRUE;
    return ::SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0) != 0 && !animate;
}

} // namespace afterglow::platform
