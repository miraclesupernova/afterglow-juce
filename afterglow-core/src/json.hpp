/// @file json.hpp
/// Just enough JSON for the client API's request and answer bodies (RFC 8259). Internal to
/// afterglow-core. Token payloads are not read here: claims_json.hpp reads those, far more
/// strictly, because a signature covers them.
///
/// The API grows additively (new fields, new codes), so the reader keeps every member and
/// callers pick the ones they know. It refuses what would make two readers disagree: a
/// repeated key, trailing content, a control character in a string, a lone surrogate, and
/// nesting deeper than kMaxJsonDepth.
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace afterglow::detail {

/// The deepest nesting read: the API's answers are two levels deep.
constexpr int kMaxJsonDepth = 16;

/// A parsed JSON value. Numbers keep their literal; strings are decoded to UTF-8.
struct JsonValue {
    enum class Type { Null, Bool, Number, String, Array, Object };
    Type type = Type::Null;
    bool boolean = false;                                   ///< When Bool.
    std::string text;                                       ///< String value or number literal.
    std::vector<JsonValue> items;                           ///< When Array.
    std::vector<std::pair<std::string, JsonValue>> members; ///< When Object, in order.

    /// The member named key of an object, or null when absent or not an object.
    const JsonValue* member(std::string_view key) const noexcept;
    /// The member's string value, or nothing when absent or not a string.
    std::optional<std::string> stringMember(std::string_view key) const;
};

/// Parses text as one JSON value, whitespace allowed around it. Nothing on any fault.
std::optional<JsonValue> parseJson(std::string_view text);

/// s as a JSON string literal, quotes included. Bytes from 0x80 pass through unchanged.
std::string jsonQuote(std::string_view s);

} // namespace afterglow::detail
