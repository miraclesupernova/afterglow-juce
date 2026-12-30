/// @file coverage.hpp
/// What a licence unlocks: its entitlements, and the releases it covers. Helpers
/// only: they answer, and the plugin decides what to do with the answer (hide a feature, show
/// an upgrade offer). The SDK never silences audio for either. The server enforces coverage
/// where it knows the release: update checks and downloads.
///
/// Pure functions of the token's claims: no IO, no locks, no allocation, so they may be called
/// from any thread, including the audio thread with a copy of the claims.
#pragma once

#include "afterglow/token.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace afterglow {

/// Whether claims are a valid licence's (Claims::valid) and grant code, matched exactly, case and
/// all, at nowUnixSeconds (Licensing::serverNow()). False for a denial, an empty code, or a code
/// not granted.
/// A code the customer pays for per period, an add-on by the month, stops at its own end, which
/// can come before the token's: the token names it in `ent_until`. There the time decides alone,
/// whether or not `ent` has the code. An entry that can't be read grants nothing.
[[nodiscard]] bool hasEntitlement(const Claims& claims, std::string_view code,
                                  std::int64_t nowUnixSeconds) noexcept;

/// Makes claims.ent the codes granted at nowUnixSeconds, by hasEntitlement()'s rule, and returns
/// when the next of them ends: kNever when none does. Call it again then, on the claims as they
/// were read. It allocates: not for the audio thread.
std::int64_t settleEntitlements(Claims& claims, std::int64_t nowUnixSeconds);

/// The major version of version, read as the server reads release versions: MAJOR.MINOR.PATCH,
/// numbers without leading zeros (at most 999999999), optional pre-release identifiers of
/// [0-9A-Za-z-] after "-" (numeric ones without leading zeros), no "v" prefix, no "+build",
/// 5 to 64 characters. Nothing for anything else.
std::optional<std::int64_t> versionMajor(std::string_view version) noexcept;

/// A build's version with the minor and patch it may leave out written as zeros: "2" is
/// "2.0.0", "1.2" is "1.2.0", "1.2-beta.1" is "1.2.0-beta.1". Build systems and hosts accept
/// such versions; the server's release versions always have all three numbers, and an update
/// check must ask with one. Anything else comes back as it is.
std::string wholeVersion(std::string_view version);

/// Whether the licence covers the build with this version and release date (Unix seconds, the
/// date compiled into the build), as the server's coverage rule decides: false when the licence
/// has a maxMajor and the version's major is above it, or has an updatesUntil and the build was
/// released after it (released at that very second is covered); true when it has neither. The
/// version is read as wholeVersion() writes it ("3.1" is "3.1.0"); one versionMajor() then
/// refuses is not covered when the licence has a maxMajor. It says
/// nothing about whether the licence is valid: ask the licence state for that.
[[nodiscard]] bool coversBuild(const Claims& claims, std::string_view version,
                               std::int64_t releaseDateUnix) noexcept;

namespace detail {

/// Whether a valid licence's `ent` has code. It doesn't look at the code's own end: only for
/// claims settleEntitlements() has gone over, as a LicenseController's View has.
[[nodiscard]] bool listsEntitlement(const Claims& claims, std::string_view code) noexcept;

} // namespace detail

} // namespace afterglow
