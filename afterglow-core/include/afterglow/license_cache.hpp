/// @file license_cache.hpp
/// The licence file's contents: what the SDK keeps between runs, shared by every format of a
/// product on a machine. Pure encoding; Storage puts the bytes on disk.
///
/// The format is text, so support can read it:
///
///     Afterglow licence cache
///     Version: 1
///     License: lic_...
///     Credential: agdc_...
///     Token: eyJ...
///     High-Water: 1795780800
///     Floating: yes
///     Offline-Request: 3q2-7w...
///
/// Rules, chosen because two plugin binaries of one product may carry different SDK versions
/// and share this file:
/// - The first line is the magic line. Lines end in LF; a CR before it is dropped.
/// - Headers are "Key: value", each key once. **Unknown keys are ignored**, so a newer SDK can
///   add a key and an older one still reads the file. Version changes only for a change older
///   readers must not misread; a reader refuses a version it does not know.
/// - Token is required, unless Offline-Request is set (an air-gapped machine that has asked
///   for a licence file and holds nothing yet). It is trusted only after verifyFor(). License,
///   Credential, High-Water, Floating and Offline-Request are optional.
/// - Offline-Request is the nonce of the device request this machine wrote last:
///   the licence file that answers it must carry it, whichever format imports it.
/// - Floating is "yes" or absent. It says the licence is floating when the token cannot (a
///   floating token ends with its lease, so the next launch usually finds it expired).
/// - At most kMaxLicenseCacheBytes.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace afterglow {

/// The largest licence file read or written, in bytes.
constexpr std::size_t kMaxLicenseCacheBytes = std::size_t{64} * 1024;

/// What the licence file holds.
struct LicenseCache {
    std::string licenseId;      ///< The licence this device holds ("lic_..."); may be empty.
    std::string credential;     ///< The device credential; may be empty.
    std::string token;          ///< The last signed token, valid or a denial. Required.
    std::int64_t highWater = 0; ///< The clock guard's high-water mark, Unix seconds; 0 if none.
    bool floating = false;      ///< The licence is floating: take a lease, never validate.
    std::string offlineRequest; ///< The pending device request's nonce; may be empty.
};

/// The file's bytes, with each field written only when set. Nothing when both the token and
/// the offline request are empty, or a field holds anything but printable ASCII (a line break would
/// split the file).
std::optional<std::string> encodeLicenseCache(const LicenseCache& cache);

/// Reads the file's bytes, or nothing if they are not a licence cache this SDK can read.
std::optional<LicenseCache> decodeLicenseCache(std::string_view bytes) noexcept;

} // namespace afterglow
