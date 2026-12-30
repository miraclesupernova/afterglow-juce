/// @file token.cpp
/// Token verification: rules 1 to 3 here, rule 4 in claims_json.cpp, rule 5 and the
/// bindings in verifyToken() and verifyFor().
#include "afterglow/token.hpp"

#include "base64url.hpp"
#include "claims_json.hpp"

extern "C" {
#include "../../third_party/monocypher/monocypher-ed25519.h"
}

namespace afterglow {
namespace {

constexpr std::string_view kHeaderPrefix = R"({"alg":"EdDSA","kid":")";
constexpr std::string_view kHeaderSuffix = R"(","typ":"JWT"})";

bool validKid(std::string_view kid) {
    if (kid.empty() || kid.size() > 64) {
        return false;
    }
    for (const char c : kid) {
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                        (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!ok) {
            return false;
        }
    }
    return true;
}

/// The kid of a header that is exactly the pinned one (rule 2).
std::optional<std::string> pinnedHeaderKid(const std::string& head) {
    const std::string_view s(head);
    if (s.size() <= kHeaderPrefix.size() + kHeaderSuffix.size() ||
        s.substr(0, kHeaderPrefix.size()) != kHeaderPrefix ||
        s.substr(s.size() - kHeaderSuffix.size()) != kHeaderSuffix) {
        return std::nullopt;
    }
    const auto kid =
        s.substr(kHeaderPrefix.size(), s.size() - kHeaderPrefix.size() - kHeaderSuffix.size());
    // Its characters are checked by the lookup: parsePublicKey() admits only valid IDs.
    return std::string(kid);
}

/// Rules 1 to 3: the decoded payload of a token whose signature verifies.
std::optional<std::string> verifiedPayload(std::string_view token,
                                           const std::vector<PublicKey>& keys) {
    if (token.size() > kMaxTokenBytes) {
        return std::nullopt;
    }
    const auto dot1 = token.find('.');
    const auto dot2 = dot1 == std::string_view::npos ? dot1 : token.find('.', dot1 + 1);
    if (dot2 == std::string_view::npos) {
        return std::nullopt;
    }
    const auto head = detail::base64urlDecode(token.substr(0, dot1));
    auto payload = detail::base64urlDecode(token.substr(dot1 + 1, dot2 - dot1 - 1));
    // A third '.' lands in the signature part, which then fails to decode.
    const auto sig = detail::base64urlDecode(token.substr(dot2 + 1));
    if (!head || !payload || !sig || sig->size() != 64) {
        return std::nullopt;
    }
    const auto kid = pinnedHeaderKid(*head);
    if (!kid) {
        return std::nullopt;
    }
    for (const auto& k : keys) {
        if (k.id != *kid) {
            continue;
        }
        const auto signedPart = token.substr(0, dot2);
        const int bad = afterglow_crypto_ed25519_check(
            reinterpret_cast<const std::uint8_t*>(sig->data()), k.key.data(),
            reinterpret_cast<const std::uint8_t*>(signedPart.data()), signedPart.size());
        return bad == 0 ? std::move(payload) : std::nullopt;
    }
    return std::nullopt;
}

} // namespace

std::optional<PublicKey> parsePublicKey(std::string_view id, std::string_view base64url) noexcept {
    try {
        const auto raw = detail::base64urlDecode(base64url);
        if (!validKid(id) || !raw || raw->size() != 32) {
            return std::nullopt;
        }
        PublicKey k;
        k.id = std::string(id);
        for (std::size_t i = 0; i < 32; ++i) {
            k.key[i] = static_cast<std::uint8_t>((*raw)[i]);
        }
        return k;
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<Claims> verifyToken(std::string_view token, const std::vector<PublicKey>& keys,
                                  std::int64_t nowUnixSeconds) noexcept {
    try {
        const auto payload = verifiedPayload(token, keys);
        auto c = payload ? detail::parseClaims(*payload) : std::nullopt;
        if (!c) {
            return std::nullopt;
        }
        const auto skew = c->offline ? kMaxOfflineClockSkewSeconds : kMaxClockSkewSeconds;
        if (c->iss != "afterglow" || nowUnixSeconds >= c->exp || c->iat > nowUnixSeconds + skew) {
            return std::nullopt;
        }
        return c;
    } catch (...) {
        return std::nullopt;
    }
}

namespace {

bool bound(const Claims& c, const Expect& want) {
    return (want.licenseId.empty() || c.sub == want.licenseId) && c.prd == want.productId &&
           c.aud == want.accountId && c.mode == want.mode && c.dev == want.deviceId &&
           (want.nonce.empty() || c.nonce == want.nonce);
}

} // namespace

std::optional<Claims> verifyFresh(std::string_view token, const std::vector<PublicKey>& keys,
                                  const Expect& want) noexcept {
    if (want.nonce.empty()) {
        return std::nullopt; // only a nonce makes an answer fresh
    }
    try {
        const auto payload = verifiedPayload(token, keys);
        auto c = payload ? detail::parseClaims(*payload) : std::nullopt;
        if (!c || c->iss != "afterglow" || c->offline || c->iat >= c->exp || !bound(*c, want)) {
            return std::nullopt;
        }
        return c;
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<Claims> verifySigned(std::string_view token, const std::vector<PublicKey>& keys,
                                   const Expect& want) noexcept {
    if (want.licenseId.empty()) {
        return std::nullopt;
    }
    try {
        const auto payload = verifiedPayload(token, keys);
        auto c = payload ? detail::parseClaims(*payload) : std::nullopt;
        return c && c->iss == "afterglow" && bound(*c, want) ? std::move(c) : std::nullopt;
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<Claims> issuedAhead(std::string_view token, const std::vector<PublicKey>& keys,
                                  std::int64_t nowUnixSeconds, const Expect& want) noexcept {
    auto c = verifySigned(token, keys, want);
    if (!c || nowUnixSeconds >= c->exp) {
        return std::nullopt;
    }
    const auto skew = c->offline ? kMaxOfflineClockSkewSeconds : kMaxClockSkewSeconds;
    return c->iat > nowUnixSeconds + skew ? std::move(c) : std::nullopt;
}

std::optional<Claims> verifyFor(std::string_view token, const std::vector<PublicKey>& keys,
                                std::int64_t nowUnixSeconds, const Expect& want) noexcept {
    if (want.licenseId.empty() && want.nonce.empty()) {
        return std::nullopt; // a stored token is always about a known licence
    }
    auto c = verifyToken(token, keys, nowUnixSeconds);
    if (!c || !bound(*c, want)) {
        return std::nullopt;
    }
    return c;
}

} // namespace afterglow
