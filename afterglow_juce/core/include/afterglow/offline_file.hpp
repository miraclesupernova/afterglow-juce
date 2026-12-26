/// @file offline_file.hpp
/// Offline activation files: the device request an air-gapped plugin writes, and
/// the licence file the customer brings back. The server reads and writes the same format;
/// vectors/offline.tsv holds both sides to it.
///
///  1. At most kMaxOfflineFileBytes. Lines end in LF, optionally after CR, and each is
///     trimmed of spaces and tabs (mail clients pad and indent).
///  2. Text before the BEGIN line and after the END line is ignored, so a file pasted into an
///     email still reads. Between them every line is printable ASCII and none starts with
///     "-----".
///  3. Headers are "Key: value": the exact key, case included; each once; any
///     order; no empty value. A header the reader does not know is ignored, so a newer server
///     or SDK can add one: Version, which is 1, changes only for what an older reader must not
///     misread. Expires is YYYY-MM-DDTHH:MM:SSZ, a real UTC
///     date and time.
///  4. A request is headers only (Version, Product, Device, Nonce), with values the API
///     accepts, and optionally the computer's details (Computer, OS, Host, Format,
///     Plugin-Version) and the SDK's version (SDK): UTF-8 with every byte above "~", and "%",
///     written as "%" and two upper-case hex digits; decoded, valid UTF-8 of at most 200 bytes, no
///     control character. A licence file is headers (Version, License, Product, Device, Expires,
///     Credential), one empty line, then the token's lines, which join into the token.
///  5. From a licence file only the credential and the token are used: verify the token with
///     verifyFor(), as the answer to the pending request (its nonce, no licence ID).
#pragma once

#include "afterglow/device_details.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace afterglow {

/// The largest offline file read, in bytes.
constexpr std::size_t kMaxOfflineFileBytes = std::size_t{16} * 1024;

/// What an air-gapped plugin asks for: this product, on this device, answered with this
/// nonce. The plugin keeps the nonce to verify the answer.
struct DeviceRequest {
    std::string productId;    ///< "prd_...".
    std::string deviceId;     ///< "agd1_...", "agp1_..." or "agn1_...".
    std::string nonce;        ///< 16 to 64 of [A-Za-z0-9_-].
    DeviceDetails device;     ///< The computer, for people: "License file ready for Studio Mac".
    std::string sdkVersion{}; ///< The SDK that wrote it (the SDK header), for support.
};

/// The request as the plugin writes it, for the customer to carry to a connected machine.
std::string deviceRequestText(const DeviceRequest& request);

/// Reads a device request (rules 1 to 4). Nothing on any fault.
std::optional<DeviceRequest> parseDeviceRequest(std::string_view text) noexcept;

/// What the SDK takes from a licence file: the device credential and the signed token.
struct LicenseFile {
    std::string credential; ///< "agdc_...".
    std::string token;      ///< The token, joined from its lines; verify it before use.
};

/// Reads a licence file (rules 1 to 5). Nothing on any fault.
std::optional<LicenseFile> parseLicenseFile(std::string_view text) noexcept;

} // namespace afterglow
