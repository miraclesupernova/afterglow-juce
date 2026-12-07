/// @file claims_json.hpp
/// Rule 4 of token.hpp: reading a token's payload into Claims as strictly as the server
/// decodes it. Internal to afterglow-core.
#pragma once

#include "afterglow/token.hpp"

#include <optional>
#include <string_view>

namespace afterglow::detail {

/// Parses raw as the claims object. Refuses anything but printable ASCII without a
/// backslash; anything but one object (spaces may precede tokens, nothing may follow the
/// closing brace); repeated or missing keys; null; a known claim's value of the wrong JSON
/// type, including a fraction, exponent or out-of-range number for an integer claim; an
/// unknown claim's value that is not JSON or nests over eight deep; and a malformed crit, or
/// one naming a claim this SDK does not know. Other unknown claims are ignored (rule 4a).
std::optional<Claims> parseClaims(std::string_view raw);

} // namespace afterglow::detail
