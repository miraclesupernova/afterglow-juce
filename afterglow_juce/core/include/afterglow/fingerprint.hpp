/// @file fingerprint.hpp
/// Device fingerprint spec v1: the device ID the SDK sends, derived from the
/// platform's machine ID. The server derives the same ID; vectors/fingerprints.tsv holds both
/// sides to it.
///
///  1. The machine ID is the platform's own: IOPlatformUUID on macOS, MachineGuid on
///     Windows, /etc/machine-id on Linux. Reading it is the adapter's job (the Fingerprint
///     port); this is the pure derivation.
///  2. Canonical form: ASCII whitespace trimmed from both ends, one pair of enclosing braces
///     removed, ASCII letters upper-cased. What remains is 16 to 128 hex digits and dashes,
///     with at least 16 hex digits.
///  3. Placeholders that many machines share are refused: every hex digit the same (all
///     zeros, all Fs) and the firmware default 03000200-0400-0500-0006-000700080009.
///  4. The ID is "agd1_" and the lowercase hex of the first 16 bytes of
///     SHA-512("afterglow-device-v1\n" + account ID + "\n" + platform + "\n" + canonical ID).
///     The account ID keeps one machine's IDs apart across merchants.
#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace afterglow {

/// The platform names spec v1 knows.
namespace platform {
constexpr std::string_view kMacOS = "macos";     ///< IOPlatformUUID.
constexpr std::string_view kWindows = "windows"; ///< MachineGuid.
constexpr std::string_view kLinux = "linux";     ///< /etc/machine-id.
} // namespace platform

/// This spec's version, as its IDs' "agd1_" prefix says.
constexpr int kFingerprintSpec = 1;

/// Where a platform's machine ID comes from (IOPlatformUUID, MachineGuid, /etc/machine-id):
/// a name diagnostics can show, never the value. Empty for a platform spec v1 doesn't know.
std::string_view machineIdSource(std::string_view platformName) noexcept;

/// The device ID of this machine for an account, or nothing when the machine ID is missing,
/// malformed or a shared placeholder (the SDK then cannot activate, rather than share an ID
/// with other machines). accountId is the account's "acc_..." ID. Never throws.
std::optional<std::string> deviceId(std::string_view accountId, std::string_view platformName,
                                    std::string_view machineId) noexcept;

} // namespace afterglow
