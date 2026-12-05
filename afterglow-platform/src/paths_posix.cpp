/// @file paths_posix.cpp
/// The home folder and the data root on macOS and Linux.
#include "afterglow/platform/paths.hpp"
#include "io.hpp"

#include <cerrno>
#include <pwd.h>
#include <unistd.h>
#include <vector>

namespace afterglow::platform {

std::optional<std::string> realHome() {
    const long hint = sysconf(_SC_GETPW_R_SIZE_MAX);
    // The hint is only a hint: a directory-service entry can be larger, and getpwuid_r then
    // fails with ERANGE until the buffer is big enough.
    for (std::size_t size = hint > 0 ? static_cast<std::size_t>(hint) : 4096;
         size <= std::size_t{1} << 20; size *= 2) {
        std::vector<char> buf(size);
        passwd pw{};
        passwd* found = nullptr;
        const int err = getpwuid_r(getuid(), &pw, buf.data(), buf.size(), &found);
        if (err == ERANGE) {
            continue;
        }
        if (err != 0 || found == nullptr || pw.pw_dir == nullptr || pw.pw_dir[0] != '/') {
            return std::nullopt;
        }
        return std::string(pw.pw_dir);
    }
    return std::nullopt;
}

std::optional<std::string> detail::dataRoot() {
    const auto home = realHome();
    if (!home) {
        return std::nullopt;
    }
#if defined(__APPLE__)
    return *home + "/Library/Application Support";
#else
    // Not $XDG_DATA_HOME: Flatpak and Snap point it into the app's own folder, as a macOS
    // sandbox does $HOME, so a DAW installed that way would keep a licence file no other host
    // sees. The default location is the same for every host.
    return *home + "/.local/share";
#endif
}

} // namespace afterglow::platform
