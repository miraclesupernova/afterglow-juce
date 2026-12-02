/// @file base64url.hpp
/// Strict unpadded base64url (RFC 4648 section 5), strict as the server's decoder: one
/// encoding per byte string, so a token cannot be re-encoded and still verify. Internal to
/// afterglow-core.
#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace afterglow::detail {

/// Decodes s, refusing padding, characters outside [A-Za-z0-9_-], a length of 1 mod 4 and
/// non-zero trailing bits.
std::optional<std::string> base64urlDecode(std::string_view s);

/// Encodes bytes, unpadded: the one spelling base64urlDecode() accepts.
std::string base64urlEncode(std::string_view bytes);

} // namespace afterglow::detail
