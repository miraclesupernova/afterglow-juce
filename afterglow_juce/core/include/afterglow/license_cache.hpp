/// @file license_cache.hpp
/// The licence file's contents: what the SDK keeps between runs, shared by every format of a
/// product on a machine. Pure encoding; Storage puts the bytes on disk.
///
/// The format is text, so support can read it:
///
///     Afterglow license cache
///     Version: 1
///     License: lic_...
///     Credential: agdc_...
///     Token: eyJ...
///     High-Water: 1795780800
///     Floating: yes
///     Borrowed-Until: 1795867200
///     Released: yes
///     Offline-Request: 3q2-7w...
///     Content-Keys: x1Yb...
///     Clock-Behind: 600
///     Trial-Token: eyJ...
///
/// Rules, chosen because two plugin binaries of one product may carry different SDK versions
/// and share this file:
/// - The first line is the magic line. Lines end in LF; a CR before it is dropped.
/// - Headers are "Key: value", each key once. **Unknown keys are kept**: a newer SDK can
///   add a key, an older one still reads the file, and writes the key back with every answer
///   about the same seat (LicenseCache::unknown). Only a new seat starts without them. Version
///   changes only for a change older readers must not misread; a reader refuses a version it
///   does not know, and writes over such a file only for a new seat (newerLicenseCache()).
/// - Token is required, unless Offline-Request is set (an air-gapped machine that has asked
///   for a licence file and holds nothing yet) or Released is (a floating seat given back holds
///   no token). It is trusted only after verifyFor(). The other keys are optional.
/// - Offline-Request is the nonce of the device request this machine wrote last:
///   the licence file that answers it must carry it, whichever format imports it.
/// - Floating is "yes" or absent. It says the licence is floating when the token cannot (a
///   floating token ends with its lease, so the next launch usually finds it expired).
/// - Borrowed-Until is the end of a borrowed floating seat: until then the seat is
///   held offline, and closing the host does not give it back.
/// - Released is "yes" or absent: the customer gave the floating seat back, so no format
///   takes one again until the customer asks (Licensing::lease()).
/// - Content-Keys is the last content_keys claim this seat was given, sealed to its credential.
///   It is kept apart from the token because a later valid token may come without it: when
///   another user of this computer activates, the credential in this file stops being the
///   activation's, and the server seals keys to that one only.
/// - Clock-Behind is how many seconds this computer's clock was behind the server's when the
///   server last answered: a launch offline adds it back when the clock alone would look set
///   back. Written only for a clock behind by more than kMaxClockSkewSeconds and by at most
///   kMaxSavedClockBehindSeconds. It only ever makes the time later, never earlier than the
///   mark, so editing it buys nothing.
/// - Trial-Token is the last valid token of a trial whose Token now denies this device a seat:
///   with both, the trial plays on to its own end (trial.hpp). Trusted only once verified.
/// - At most kMaxLicenseCacheBytes.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace afterglow {

/// The largest licence file read or written, in bytes.
constexpr std::size_t kMaxLicenseCacheBytes = std::size_t{64} * 1024;

/// What the licence file holds.
struct LicenseCache {
    std::string licenseId;          ///< The licence this device holds ("lic_..."); may be empty.
    std::string credential;         ///< The device credential; may be empty.
    std::string token;              ///< The last signed token, valid or a denial. Required.
    std::int64_t highWater = 0;     ///< The clock guard's high-water mark, Unix seconds; 0 if none.
    bool floating = false;          ///< The licence is floating: take a lease, never validate.
    std::string offlineRequest;     ///< The pending device request's nonce; may be empty.
    std::int64_t borrowedUntil = 0; ///< A borrowed seat's end, Unix seconds; 0 if none.
    bool released = false;          ///< The floating seat was given back: no token is kept.
    std::string contentKeys{};      ///< The last content_keys claim given; may be empty.
    std::int64_t clockBehind = 0;   ///< Seconds this clock was behind the server's; 0 if none.
    std::string trialToken{};       ///< A denied trial's last valid token; may be empty.
    /// The lines whose keys this SDK does not know ("Key: value"), in the file's order.
    std::vector<std::string> unknown{};
};

/// The file's bytes, with each field written only when set. Nothing when the token is empty
/// and neither an offline request nor a released seat explains it, or a field holds anything
/// but printable ASCII (a line break would split the file). The unknown lines are left out if
/// the file would pass kMaxLicenseCacheBytes with them.
std::optional<std::string> encodeLicenseCache(const LicenseCache& cache);

/// Reads the file's bytes, or nothing if they are not a licence cache this SDK can read.
std::optional<LicenseCache> decodeLicenseCache(std::string_view bytes) noexcept;

/// Whether bytes are a licence file of a later Version, written by a newer SDK: not readable
/// here, and still another plugin's licence, so not to be written over but by a new seat.
bool newerLicenseCache(std::string_view bytes) noexcept;

} // namespace afterglow
