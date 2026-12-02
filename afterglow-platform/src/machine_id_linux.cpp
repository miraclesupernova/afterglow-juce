/// @file machine_id_linux.cpp
/// Linux machine ID: /etc/machine-id (systemd), else the D-Bus copy older systems keep.
#include "afterglow/fingerprint.hpp"
#include "afterglow/platform/machine_id.hpp"

#include <fstream>

namespace afterglow::platform {

std::string_view PlatformFingerprint::platformName() const {
    return afterglow::platform::kLinux;
}

std::optional<std::string> PlatformFingerprint::machineId() const {
    for (const char* path : {"/etc/machine-id", "/var/lib/dbus/machine-id"}) {
        std::ifstream in(path);
        std::string line;
        // "uninitialized" is systemd's placeholder early in the first boot.
        if (in && std::getline(in, line) && !line.empty() && line != "uninitialized") {
            return line;
        }
    }
    return std::nullopt;
}

} // namespace afterglow::platform
