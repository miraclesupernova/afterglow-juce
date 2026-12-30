/// @file token.hpp
/// Verifying the signed tokens the Afterglow API returns, by the server's own rules, checked
/// against the vectors the server signs (vectors/tokens.tsv).
///
/// A token is accepted only if all of these hold:
///  1. At most kMaxTokenBytes, exactly three parts separated by '.', each unpadded
///     base64url with zero trailing bits.
///  2. The header is byte for byte {"alg":"EdDSA","kid":"<kid>","typ":"JWT"}, with a kid of
///     [A-Za-z0-9_-]{1,64} that is one of the keys given. No header parser, no algorithm
///     choice: "none" and HS256-with-the-public-key cannot apply.
///  3. The Ed25519 signature (RFC 8032, SHA-512) over "<header>.<payload>"
///     verifies.
///  4. The payload is printable ASCII without a backslash, and one JSON object with exact,
///     unique keys, every required claim present with its JSON type (never null).
///  4a. A claim this SDK does not know is ignored, whatever its JSON value (nested at most
///     eight deep), unless the token's crit claim names it. crit, when present, is a
///     non-empty array of distinct claim names, each present and none of them crit; a token
///     whose crit names a claim this SDK does not know is refused. A server adds claims that
///     only inform freely; one that restricts use goes in crit, so an older build refuses
///     the token instead of ignoring the restriction.
///  5. iss is "afterglow"; now < exp; iat <= now + the clock skew (a day for an offline
///     file's token, whose machine's clock is never synced).
///
/// verifyFor() adds the bindings: this licence, product, account, mode, device and, for a
/// token answering a request, that request's nonce.
///
/// Nothing here throws, allocates on the audio thread or reads a clock: call it from the
/// controller's background thread with the time passed in.
#pragma once

#include "afterglow/clock_guard.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace afterglow {

/// The largest token accepted, in bytes.
constexpr std::size_t kMaxTokenBytes = 4096;
// How far ahead of the verifier's clock a token's iat may be: kMaxClockSkewSeconds, shared
// with the clock guard (clock_guard.hpp), so one constant pins both.
/// The same allowance for a token with offline: true.
constexpr std::int64_t kMaxOfflineClockSkewSeconds = std::int64_t{24} * 60 * 60;

/// One of the account's published Ed25519 public keys (GET /v1/signing_keys), embedded in
/// the plugin at build time.
struct PublicKey {
    std::string id;                     ///< The key ID, a token's kid.
    std::array<std::uint8_t, 32> key{}; ///< The raw Ed25519 public key.
};

/// Decodes a public key as the API publishes it (unpadded base64url of 32 bytes).
std::optional<PublicKey> parsePublicKey(std::string_view id, std::string_view base64url) noexcept;

/// The signed content of a token. Optional claims are zero, false or empty when absent.
struct Claims {
    std::string iss;              ///< Always "afterglow".
    std::string sub;              ///< Licence ID; empty in an activation's NOT_FOUND answer.
    std::string prd;              ///< Product ID.
    std::string aud;              ///< Account ID.
    std::string mode;             ///< "live" or "test".
    std::string dev;              ///< Device ID.
    std::string nonce;            ///< The nonce of the request it answers.
    bool valid = false;           ///< Whether the licence is usable on this device.
    std::string code;             ///< The result code, e.g. "VALID" or "REVOKED".
    std::int64_t iat = 0;         ///< Issued at, Unix seconds.
    std::int64_t validatedAt = 0; ///< When the server decided, Unix seconds.
    std::int64_t exp = 0;         ///< Expires, Unix seconds.
    std::int64_t leaseUntil = 0;  ///< A floating seat's lease end; 0 when not floating.
    bool trial = false;           ///< A trial licence.
    bool offline = false;         ///< From an offline licence file.
    std::string ent;              ///< Entitlement codes, sorted, space-separated.
    /// When codes the customer pays for per period stop, those that do before the token:
    /// "code=unix seconds", space-separated. Read it through hasEntitlement() with a time
    /// (coverage.hpp).
    std::string entUntil;
    std::int64_t updatesUntil = 0; ///< Last release date covered, Unix seconds; 0 if none.
    std::int64_t maxMajor = 0;     ///< Highest major version covered; 0 if none.
    /// A licence sold by subscription: on its every token, valid or denied (a lapse too).
    bool subscription = false;
    /// The end of what the subscription paid for, Unix seconds; 0 when not a subscription or
    /// when owned. The licence itself works a grace past it, until graceUntil.
    std::int64_t paidThrough = 0;
    /// With paidThrough: the licence's own expiry, the end of the grace past what was paid,
    /// Unix seconds. exp is at most the offline grace away, so it cannot say this. 0 when
    /// absent.
    std::int64_t graceUntil = 0;
    bool owned = false; ///< Rent-to-own made the subscription's licence the buyer's for good.
    /// A trial's own end, Unix seconds; 0 when absent. exp is at most the offline grace away,
    /// so for a longer trial only this says how many days are left.
    std::int64_t trialUntil = 0;
    /// Whom the licence is for, as the seller gave it, in UTF-8: on a valid token only, and
    /// empty when the licence has no owner, the seller gave no name, or the claim is not a
    /// well-formed encoding (claimText()). They only inform: show them, never decide by them.
    std::string customerName;
    std::string customerEmail;
    /// The product's content keys, sealed to this device's credential (content.hpp): on a valid
    /// token only, and empty when the seller uses none or this device's credential is no longer
    /// the activation's.
    std::string contentKeys;
};

/// A customer_name or customer_email claim as text, or nothing. The claim is percent-encoded so
/// the payload stays printable ASCII without escapes: a byte stands for itself when it is
/// printable ASCII other than " % & < > and backslash, and every other byte is %XX in
/// upper-case hex. Anything else (a stray %, lower-case hex, an escaped byte that stands for
/// itself, a byte that should have been escaped) is refused, as is text that is not UTF-8 or
/// holds a control character, so one text has one spelling (vectors/claim_text.tsv).
std::optional<std::string> claimText(std::string_view encoded);

/// What a client knows the token must be about.
struct Expect {
    /// The token's sub. Empty only when activating, where the client learns the licence
    /// from the token; nonce must then be set.
    std::string licenseId;
    std::string productId; ///< prd.
    std::string accountId; ///< aud.
    std::string mode;      ///< "live" or "test".
    std::string deviceId;  ///< dev.
    /// The nonce of the request the token answers; empty only when reading back a stored
    /// token.
    std::string nonce;
};

/// Rules 1 to 5: the token's claims, or nothing. Says nothing about what the token is
/// about; clients use verifyFor().
std::optional<Claims> verifyToken(std::string_view token, const std::vector<PublicKey>& keys,
                                  std::int64_t nowUnixSeconds) noexcept;

/// verifyToken() plus the binding checks. Any failure is the same empty result, so nothing
/// can probe which check failed.
std::optional<Claims> verifyFor(std::string_view token, const std::vector<PublicKey>& keys,
                                std::int64_t nowUnixSeconds, const Expect& want) noexcept;

/// The claims of a stored token that is genuine and about want, whatever the time: not proof that
/// anything may play, only of what the server last said and when (validatedAt), which orders two
/// answers. Nothing without a licence ID to check it against.
std::optional<Claims> verifySigned(std::string_view token, const std::vector<PublicKey>& keys,
                                   const Expect& want) noexcept;

/// The claims of a stored token that verifyFor() refuses only because it was issued more than
/// the allowed skew ahead of nowUnixSeconds: genuine, about want, not yet expired, but from the
/// future as this machine's clock sees it, so this computer's clock is behind the server's.
/// Nothing for any other token.
std::optional<Claims> issuedAhead(std::string_view token, const std::vector<PublicKey>& keys,
                                  std::int64_t nowUnixSeconds, const Expect& want) noexcept;

/// The server's answer to a request this client just made over the network: verifyFor()'s
/// checks, but its times judged on the server's clock, not this machine's. want.nonce must be
/// the request's fresh nonce, which is what makes the answer fresh: a captured token answers
/// another nonce and is refused. The token must still be live when the server signed it
/// (iat before exp). A machine whose clock runs fast or slow thus still hears a denial, and
/// Licensing measures the skew from the answer. Never for a stored token or an
/// offline licence file, whose age only this machine's clock can judge.
std::optional<Claims> verifyFresh(std::string_view token, const std::vector<PublicKey>& keys,
                                  const Expect& want) noexcept;

} // namespace afterglow
