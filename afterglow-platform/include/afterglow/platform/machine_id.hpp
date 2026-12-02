/// @file machine_id.hpp
/// The Fingerprint port for this platform: its name in fingerprint spec v1 and its raw
/// machine ID. afterglow::deviceId() turns these into the device ID.
#pragma once

#include <afterglow/ports.hpp>

namespace afterglow::platform {

/// macOS: IOPlatformUUID from the IORegistry. Linux: /etc/machine-id, else
/// /var/lib/dbus/machine-id.
class PlatformFingerprint final : public Fingerprint {
  public:
    std::string_view platformName() const override;
    std::optional<std::string> machineId() const override;
};

} // namespace afterglow::platform
