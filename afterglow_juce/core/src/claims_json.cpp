/// @file claims_json.cpp
/// A reader for exactly one shape of JSON: an object in printable ASCII with no escapes, whose
/// known claims are strings, integers and booleans. A claim it does not know is skipped,
/// whatever its JSON value, unless the crit claim names it (rule 4a in token.hpp). Anything
/// else is refused, never guessed at, so the SDK and the server can never read one payload
/// two ways.
#include "claims_json.hpp"

#include "claims_reader.hpp"
#include "utf8.hpp"

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace afterglow::detail {
namespace {

using claimsjson::Kind;
using claimsjson::Reader;
using claimsjson::Value;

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
    {"subscription", Kind::Bool, false},
    {"paid_through", Kind::Integer, false},
    {"grace_until", Kind::Integer, false},
    {"owned", Kind::Bool, false},
    {"trial_until", Kind::Integer, false},
    {"customer_name", Kind::String, false},
    {"customer_email", Kind::String, false},
    {"content_keys", Kind::String, false},
    {"ent_until", Kind::String, false},
};
constexpr std::size_t kFieldCount = sizeof kFields / sizeof kFields[0];
// assign() gives the last field the switch's default: a new claim needs its own case there.
static_assert(kFieldCount == 27, "a new claim needs its case in assign()");

/// The claim listing the claims a reader must understand to accept the token.
constexpr std::string_view kCrit = "crit";

/// How deep an unknown claim's value may nest arrays and objects: the server's bound too, so
/// the two never read one payload two ways (vectors/tokens.tsv covers the limit).
constexpr int kMaxUnknownDepth = 8;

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
    case 17:
        c.maxMajor = v.number;
        break;
    case 18:
        c.subscription = v.flag;
        break;
    case 19:
        c.paidThrough = v.number;
        break;
    case 20:
        c.graceUntil = v.number;
        break;
    case 21:
        c.owned = v.flag;
        break;
    case 22:
        c.trialUntil = v.number;
        break;
    // The owner's text, shown only: a malformed one shows nothing.
    case 23:
        c.customerName = claimText(v.text).value_or("");
        break;
    case 24:
        c.customerEmail = claimText(v.text).value_or("");
        break;
    case 25:
        c.contentKeys = v.text;
        break;
    default:
        c.entUntil = v.text;
        break;
    }
}

/// What one payload holds beyond its known claims: the names of the unknown ones, and crit.
struct Extra {
    std::vector<std::string> unknown;
    std::optional<std::vector<std::string>> crit;
    bool critSeen = false;
};

/// Reads the member named key into claims or extra; false refuses the payload.
bool readMember(Reader& r, const std::string& key, Claims& claims, bool (&seen)[kFieldCount],
                Extra& extra) {
    if (key == kCrit) {
        if (extra.critSeen) {
            return false;
        }
        extra.critSeen = true;
        extra.crit = r.strings();
        return extra.crit.has_value();
    }
    const int index = fieldIndex(key);
    if (index < 0) {
        if (std::find(extra.unknown.begin(), extra.unknown.end(), key) != extra.unknown.end()) {
            return false;
        }
        extra.unknown.push_back(key);
        return r.skip(kMaxUnknownDepth);
    }
    if (seen[index]) {
        return false;
    }
    const auto value = r.value();
    if (!value || value->kind != kFields[index].kind) {
        return false;
    }
    seen[index] = true;
    assign(claims, static_cast<std::size_t>(index), *value);
    return true;
}

/// Rule 4a: crit, when present, is a non-empty list of distinct claims in the payload, none
/// of them crit, and every one a claim this SDK knows.
bool critHolds(const Extra& extra, const bool (&seen)[kFieldCount]) {
    if (!extra.critSeen) {
        return true;
    }
    const auto& names = *extra.crit;
    if (names.empty()) {
        return false;
    }
    for (std::size_t i = 0; i < names.size(); ++i) {
        const int index = fieldIndex(names[i]);
        if (index < 0 || !seen[index] ||
            std::find(names.begin(), names.begin() + static_cast<std::ptrdiff_t>(i), names[i]) !=
                names.begin() + static_cast<std::ptrdiff_t>(i)) {
            return false; // unknown (crit itself included), absent or repeated
        }
    }
    return true;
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
    Extra extra;
    bool first = true;
    while (!r.take('}')) {
        if (!first && !r.take(',')) {
            return std::nullopt;
        }
        first = false;
        const auto key = r.string();
        if (!key || !r.take(':') || !readMember(r, *key, claims, seen, extra)) {
            return std::nullopt;
        }
    }
    if (!r.atEnd() || !critHolds(extra, seen)) {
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

namespace afterglow {
namespace {

bool literalClaimByte(unsigned char b) {
    return b >= 0x20 && b <= 0x7E && b != '"' && b != '%' && b != '&' && b != '<' && b != '>' &&
           b != '\\';
}

int upperHexDigit(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    return c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

/// A C0 or C1 control character, or DEL, in well-formed UTF-8.
bool hasControl(std::string_view s) {
    for (std::size_t i = 0; i < s.size(); ++i) {
        const auto b = static_cast<unsigned char>(s[i]);
        if (b < 0x20 || b == 0x7F) {
            return true;
        }
        // U+0080 to U+009F are C2 80 to C2 9F.
        if (b == 0xC2 && i + 1 < s.size() && static_cast<unsigned char>(s[i + 1]) <= 0x9F) {
            return true;
        }
    }
    return false;
}

} // namespace

std::optional<std::string> claimText(std::string_view encoded) {
    std::string out;
    out.reserve(encoded.size());
    for (std::size_t i = 0; i < encoded.size(); ++i) {
        const auto b = static_cast<unsigned char>(encoded[i]);
        if (b != '%') {
            if (!literalClaimByte(b)) {
                return std::nullopt;
            }
            out.push_back(static_cast<char>(b));
            continue;
        }
        if (i + 2 >= encoded.size()) {
            return std::nullopt;
        }
        const int hi = upperHexDigit(encoded[i + 1]);
        const int lo = upperHexDigit(encoded[i + 2]);
        if (hi < 0 || lo < 0 || literalClaimByte(static_cast<unsigned char>(hi * 16 + lo))) {
            return std::nullopt;
        }
        out.push_back(static_cast<char>(hi * 16 + lo));
        i += 2;
    }
    if (!utf8::valid(out) || hasControl(out)) {
        return std::nullopt;
    }
    return out;
}

} // namespace afterglow
