/// @file licensing_events.hpp
/// What a token means for the state machine. Internal to afterglow-core.
#pragma once

#include "afterglow/license_state.hpp"
#include "afterglow/token.hpp"

#include <cstdint>
#include <optional>

namespace afterglow::detail {

/// A token that grants: valid, with the code that says so.
bool isValid(const Claims& claims) noexcept;

/// The event a token brings. newSeat marks an activation's or a trial's valid answer
/// (Activated, not Validated); their denials say nothing about the licence in hand, so the
/// caller applies none. A code this SDK does not know is a denial (the API adds codes).
Event eventFor(const Claims& claims, bool newSeat, bool fresh, std::int64_t nowMs) noexcept;

/// The token iat the clock guard compares with: none for an offline file's token, whose
/// machine's clock may sit a day off the server's (kMaxOfflineClockSkewSeconds).
inline std::int64_t guardedIat(const std::optional<Claims>& claims) noexcept {
    return claims && !claims->offline ? claims->iat : 0;
}

} // namespace afterglow::detail
