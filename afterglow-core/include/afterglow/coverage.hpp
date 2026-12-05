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
#include <string_view>

namespace afterglow {

/// Whether claims are a valid licence's (Claims::valid) and carry entitlement code in `ent`,
/// matched exactly, case and all. False for a denial, an empty code, or a code not granted.
bool hasEntitlement(const Claims& claims, std::string_view code) noexcept;

/// The major version of version, read as the server reads release versions: MAJOR.MINOR.PATCH,
/// numbers without leading zeros (at most 999999999), optional pre-release identifiers of
/// [0-9A-Za-z-] after "-" (numeric ones without leading zeros), no "v" prefix, no "+build",
/// 5 to 64 characters. Nothing for anything else.
std::optional<std::int64_t> versionMajor(std::string_view version) noexcept;

/// Whether the licence covers the build with this version and release date (Unix seconds, the
/// date compiled into the build), as the server's coverage rule decides: false when the licence
/// has a maxMajor and the version's major is above it, or has an updatesUntil and the build was
/// released after it (released at that very second is covered); true when it has neither. A
/// version versionMajor() refuses is not covered when the licence has a maxMajor. It says
/// nothing about whether the licence is valid: ask the licence state for that.
bool coversBuild(const Claims& claims, std::string_view version,
                 std::int64_t releaseDateUnix) noexcept;

} // namespace afterglow
