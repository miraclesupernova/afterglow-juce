/// @file paths_posix.cpp
/// Licence folder resolution on macOS and Linux.
#include "afterglow/platform/paths.hpp"

#include <cerrno>
#include <pwd.h>
#include <unistd.h>
#include <vector>

namespace afterglow::platform {
namespace {

bool afterglowId(std::string_view id, std::string_view prefix) {
    if (id.size() <= prefix.size() || id.size() > 64 || id.substr(0, prefix.size()) != prefix) {
        return false;
    }
    for (const char c : id.substr(prefix.size())) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z'))) {
            return false;
        }
    }
    return true;
}

} // namespace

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

std::optional<std::string> licenseDirectory(std::string_view accountId,
                                            std::string_view productId) {
    if (!afterglowId(accountId, "acc_") || !afterglowId(productId, "prd_")) {
        return std::nullopt;
    }
    const auto home = realHome();
    if (!home) {
        return std::nullopt;
    }
#if defined(__APPLE__)
    std::string base = *home + "/Library/Application Support";
#else
    // Not $XDG_DATA_HOME: Flatpak and Snap point it into the app's own folder, as a macOS
    // sandbox does $HOME, so a DAW installed that way would keep a licence file no other host
    // sees. The default location is the same for every host.
    std::string base = *home + "/.local/share";
#endif
    return base + "/Afterglow/" + std::string(accountId) + "/" + std::string(productId);
}

std::string licenseFile(const std::string& directory) {
    return directory + "/license.agl";
}
std::string lockFile(const std::string& directory) {
    return directory + "/license.lock";
}

} // namespace afterglow::platform
