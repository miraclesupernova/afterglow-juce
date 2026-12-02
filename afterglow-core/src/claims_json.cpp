/// @file claims_json.cpp
/// A reader for exactly one shape of JSON: a flat object of strings, integers and booleans
/// in printable ASCII with no escapes. Anything else is refused, never guessed at, so the
/// SDK and the server can never read one payload two ways.
#include "claims_json.hpp"

#include <cstdint>
#include <limits>
#include <string>

namespace afterglow::detail {
namespace {

enum class Kind { String, Integer, Bool };

/// A claim's slot in Claims and the JSON type it must have.
struct Field {
    const char* key;
    Kind kind;
    bool required;
};

constexpr Field kFields[] = {
    {"iss", Kind::String, true},
    {"sub", Kind::String, true},
    {"prd", Kind::String, true},
    {"aud", Kind::String, true},
    {"mode", Kind::String, true},
    {"dev", Kind::String, true},
    {"nonce", Kind::String, true},
    {"valid", Kind::Bool, true},
    {"code", Kind::String, true},
    {"iat", Kind::Integer, true},
    {"validated_at", Kind::Integer, true},
    {"exp", Kind::Integer, true},
    {"lease_until", Kind::Integer, false},
    {"trial", Kind::Bool, false},
    {"offline", Kind::Bool, false},
    {"ent", Kind::String, false},
    {"updates_until", Kind::Integer, false},
    {"max_major", Kind::Integer, false},
};
constexpr std::size_t kFieldCount = sizeof kFields / sizeof kFields[0];

/// A parsed scalar.
struct Value {
    Kind kind = Kind::String;
    std::string text;      ///< A string's contents.
    std::int64_t number{}; ///< An integer's value.
    bool flag = false;     ///< A boolean's value.
};

class Reader {
  public:
    explicit Reader(std::string_view s) : s_(s) {}

    void skipSpaces() {
        while (pos_ < s_.size() && s_[pos_] == ' ') {
            ++pos_;
        }
    }
    bool take(char c) {
        skipSpaces();
        if (pos_ < s_.size() && s_[pos_] == c) {
            ++pos_;
            return true;
        }
        return false;
    }
    bool atEnd() const { return pos_ == s_.size(); }

    std::optional<std::string> string() {
        if (!take('"')) {
            return std::nullopt;
        }
        const auto close = s_.find('"', pos_);
        if (close == std::string_view::npos) {
            return std::nullopt;
        }
        std::string out(s_.substr(pos_, close - pos_));
        pos_ = close + 1;
        return out;
    }

    /// A scalar value. A JSON number that is not a plain integer in int64 range (a
    /// fraction, an exponent, a leading zero, overflow) is refused: every numeric claim is
    /// an integer, so the server would refuse it too. A fraction or exponent stops the
    /// digits, and the object then fails at the '.' or 'e' where a ',' or '}' must be.
    std::optional<Value> value() {
        skipSpaces();
        if (pos_ >= s_.size()) {
            return std::nullopt;
        }
        const char c = s_[pos_];
        if (c == '"') {
            auto text = string();
            return text ? std::optional<Value>(Value{Kind::String, *text, 0, false}) : std::nullopt;
        }
        if (literal("true")) {
            return Value{Kind::Bool, {}, 0, true};
        }
        if (literal("false")) {
            return Value{Kind::Bool, {}, 0, false};
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            return integer();
        }
        return std::nullopt; // null, arrays, objects
    }

  private:
    bool literal(std::string_view word) {
        if (s_.substr(pos_, word.size()) != word) {
            return false;
        }
        pos_ += word.size();
        return true;
    }

    std::optional<Value> integer() {
        const bool negative = s_[pos_] == '-';
        pos_ += negative ? 1 : 0;
        const auto start = pos_;
        while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') {
            ++pos_;
        }
        const auto digits = s_.substr(start, pos_ - start);
        if (digits.empty() || (digits.size() > 1 && digits[0] == '0')) {
            return std::nullopt;
        }
        // Accumulate negatively: int64's range is one larger below zero.
        std::int64_t v = 0;
        constexpr auto lowest = std::numeric_limits<std::int64_t>::min();
        for (const char d : digits) {
            const int digit = d - '0';
            if (v < (lowest + digit) / 10) {
                return std::nullopt;
            }
            v = v * 10 - digit;
        }
        if (!negative) {
            if (v == lowest) {
                return std::nullopt;
            }
            v = -v;
        }
        return Value{Kind::Integer, {}, v, false};
    }

    std::string_view s_;
    std::size_t pos_ = 0;
};

bool plainAscii(std::string_view raw) {
    for (const char c : raw) {
        const auto b = static_cast<unsigned char>(c);
        if (b < 0x20 || b > 0x7E || c == '\\') {
            return false;
        }
    }
    return true;
}

int fieldIndex(const std::string& key) {
    for (std::size_t i = 0; i < kFieldCount; ++i) {
        if (key == kFields[i].key) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void assign(Claims& c, std::size_t field, const Value& v) {
    std::string* strings[] = {&c.iss, &c.sub, &c.prd, &c.aud, &c.mode, &c.dev, &c.nonce};
    switch (field) {
    case 0:
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
    case 6:
        *strings[field] = v.text;
        break;
    case 7:
        c.valid = v.flag;
        break;
    case 8:
        c.code = v.text;
        break;
    case 9:
        c.iat = v.number;
        break;
    case 10:
        c.validatedAt = v.number;
        break;
    case 11:
        c.exp = v.number;
        break;
    case 12:
        c.leaseUntil = v.number;
        break;
    case 13:
        c.trial = v.flag;
        break;
    case 14:
        c.offline = v.flag;
        break;
    case 15:
        c.ent = v.text;
        break;
    case 16:
        c.updatesUntil = v.number;
        break;
    default:
        c.maxMajor = v.number;
        break;
    }
}

} // namespace

std::optional<Claims> parseClaims(std::string_view raw) {
    if (!plainAscii(raw)) {
        return std::nullopt;
    }
    Reader r(raw);
    if (!r.take('{')) {
        return std::nullopt;
    }
    Claims claims;
    bool seen[kFieldCount] = {};
    bool first = true;
    while (!r.take('}')) {
        if (!first && !r.take(',')) {
            return std::nullopt;
        }
        first = false;
        const auto key = r.string();
        const int index = key ? fieldIndex(*key) : -1;
        if (index < 0 || seen[index] || !r.take(':')) {
            return std::nullopt;
        }
        const auto value = r.value();
        if (!value || value->kind != kFields[index].kind) {
            return std::nullopt;
        }
        seen[index] = true;
        assign(claims, static_cast<std::size_t>(index), *value);
    }
    if (!r.atEnd()) {
        return std::nullopt;
    }
    for (std::size_t i = 0; i < kFieldCount; ++i) {
        if (kFields[i].required && !seen[i]) {
            return std::nullopt;
        }
    }
    return claims;
}

} // namespace afterglow::detail
