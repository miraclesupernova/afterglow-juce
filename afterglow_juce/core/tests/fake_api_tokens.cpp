/// @file fake_api_tokens.cpp
/// The fake client API's tokens: what a decision's claims are, and their signing.
#include "base64url.hpp"
#include "fake_api.hpp"
#include "json.hpp"

#include <algorithm>
#include <stdexcept>

extern "C" {
#include "monocypher-ed25519.h"
}

namespace afterglow::test {
namespace {

constexpr std::int64_t kDenialSeconds = 60 * 60;

std::string q(const std::string& s) {
    return detail::jsonQuote(s);
}

} // namespace

std::string FakeApi::sign(const std::string& payload) const {
    const std::string signingInput =
        detail::base64urlEncode(std::string(R"({"alg":"EdDSA","kid":")") + kFakeKid +
                                R"(","typ":"JWT"})") +
        "." + detail::base64urlEncode(payload);
    std::uint8_t sig[64];
    afterglow_crypto_ed25519_sign(sig, secret_,
                                  reinterpret_cast<const std::uint8_t*>(signingInput.data()),
                                  signingInput.size());
    return signingInput + "." +
           detail::base64urlEncode(std::string(reinterpret_cast<const char*>(sig), sizeof sig));
}

void FakeApi::resign(std::string& body, const std::string& from, const std::string& to) const {
    const std::string key = "\"token\":\"";
    const auto at = body.find(key) + key.size();
    const auto end = body.find('"', at);
    const std::string token = body.substr(at, end - at);
    const auto dot1 = token.find('.');
    const auto dot2 = token.find('.', dot1 + 1);
    std::string payload = detail::base64urlDecode(token.substr(dot1 + 1, dot2 - dot1 - 1)).value();
    if (!from.empty()) {
        const auto hit = payload.find(from);
        if (hit == std::string::npos) {
            throw std::invalid_argument("not in the token: " + from);
        }
        payload.replace(hit, from.size(), to);
    }
    body.replace(at, end - at, sign(payload));
}

std::string FakeApi::newCredential() {
    std::string c = "agdc_";
    int n = ++minted_;
    for (int i = 0; i < 32; ++i) {
        c.push_back("abcdefghijklmnopqrstuvwxyz234567"[n % 32]);
        n = n / 32 + i;
    }
    return c;
}

std::string FakeApi::token(const Request& r, const std::string& sub, const std::string& code,
                           const FakeLicense* l, std::int64_t leaseUntil,
                           std::int64_t offlineUntil) const {
    const std::int64_t now = clock_.nowUnixSeconds();
    const bool valid = code == "VALID";
    std::int64_t exp = now + (valid ? kGrace : kDenialSeconds);
    if (valid && leaseUntil != 0) {
        exp = std::min(exp, leaseUntil);
    }
    if (valid && offlineUntil != 0) {
        exp = offlineUntil; // an offline file lasts its own length, past the grace
    }
    if (valid && l != nullptr && l->expiresAt != 0) {
        exp = std::min(exp, l->expiresAt);
    }
    std::string p = "{\"iss\":\"afterglow\",\"sub\":" + q(sub) + ",\"prd\":" + q(kFakeProduct) +
                    ",\"aud\":" + q(kFakeAccount) + ",\"mode\":\"test\",\"dev\":" + q(r.device) +
                    ",\"nonce\":" + q(r.nonce) + ",\"valid\":" + (valid ? "true" : "false") +
                    ",\"code\":" + q(code) + ",\"iat\":" + std::to_string(now) +
                    ",\"validated_at\":" + std::to_string(now) + ",\"exp\":" + std::to_string(exp);
    if (valid && leaseUntil != 0) {
        p += ",\"lease_until\":" + std::to_string(leaseUntil);
    }
    if (l != nullptr && l->trial) {
        p += ",\"trial\":true";
        if (l->expiresAt != 0) { // the trial's own end, which exp may not reach
            p += ",\"trial_until\":" + std::to_string(l->expiresAt);
        }
    }
    if (valid && offlineUntil != 0) {
        p += ",\"offline\":true";
    }
    // As the server: valid tokens only, each claim absent when empty.
    if (valid && l != nullptr && !l->ent.empty()) {
        p += ",\"ent\":" + q(l->ent);
    }
    if (valid && l != nullptr && !l->entUntil.empty()) {
        p += ",\"ent_until\":" + q(l->entUntil);
    }
    if (valid && l != nullptr && l->updatesUntil != 0) {
        p += ",\"updates_until\":" + std::to_string(l->updatesUntil);
    }
    if (valid && l != nullptr && l->maxMajor != 0) {
        p += ",\"max_major\":" + std::to_string(l->maxMajor);
    }
    p += valid && l != nullptr ? l->ownerClaims : std::string();
    if (valid && l != nullptr) {
        p += contentClaim(r, sub);
    }
    if (l != nullptr && !sub.empty() && l->subscription) { // any token about the licence
        p += ",\"subscription\":true";
        p += l->owned ? std::string(",\"owned\":true")
                      : ",\"paid_through\":" + std::to_string(l->paidThrough);
    }
    return sign(p + "}");
}

HttpResponse FakeApi::answer(const Request& r, const std::string& sub, const std::string& code,
                             const FakeLicense* l, std::int64_t leaseUntil,
                             const std::string& credential) const {
    std::string body = "{\"valid\":" + std::string(code == "VALID" ? "true" : "false") +
                       ",\"code\":" + q(code) +
                       ",\"token\":" + q(token(r, sub, code, l, leaseUntil));
    if (!credential.empty()) {
        body += ",\"license_id\":" + q(sub) + ",\"activation_id\":\"act_01\"" +
                ",\"device_credential\":" + q(credential);
    }
    body += ",\"added_later\":{\"nested\":[1,2,{\"x\":null}]}}"; // the API grows additively
    if (tamper) {
        tamper(body);
    }
    return {200, body};
}

} // namespace afterglow::test
