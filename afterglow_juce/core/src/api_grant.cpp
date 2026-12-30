/// @file api_grant.cpp
/// Activation by account's calls: start a device grant, poll it, cancel it.
#include "afterglow/api_client.hpp"
#include "api_wire.hpp"
#include "json.hpp"

#include <algorithm>
#include <string>

namespace afterglow {
namespace {

using wire::failure;
using wire::kMaxAnswerBytes;
using wire::kMaxUserCodeBytes;
using wire::member;
using wire::pageShaped;
using wire::refused;
using wire::secretShaped;
using wire::transient;
using wire::unreachable;
using wire::visible;
using wire::withDevice;

/// The longest a code is waited for, and between two polls: a server that says more is asked
/// again sooner than it needs, no worse.
constexpr std::int64_t kMaxGrantSeconds = 3600;
constexpr std::int64_t kMaxIntervalSeconds = 300;

/// A whole number of at least 0, brought within 1 to most; nothing for anything else.
std::optional<std::int64_t> secondsIn(const detail::JsonValue& doc, std::string_view key,
                                      std::int64_t most) {
    const auto* v = doc.member(key);
    if (v == nullptr || v->type != detail::JsonValue::Type::Number || v->text.empty() ||
        !std::all_of(v->text.begin(), v->text.end(), [](char c) { return c >= '0' && c <= '9'; })) {
        return std::nullopt;
    }
    const std::int64_t n = v->text.size() > 9 ? most : std::stoll(v->text);
    return std::clamp<std::int64_t>(n, 1, most);
}

/// The grant in a 200, checked field by field: a garbled one is unreachable, not shown.
std::optional<DeviceGrant> readGrant(const detail::JsonValue& doc) {
    DeviceGrant g;
    g.deviceCode = doc.stringMember("device_code").value_or("");
    g.userCode = doc.stringMember("user_code").value_or("");
    g.verificationUri = doc.stringMember("verification_uri").value_or("");
    g.verificationUriComplete = doc.stringMember("verification_uri_complete").value_or("");
    const auto expires = secondsIn(doc, "expires_in", kMaxGrantSeconds);
    if (!secretShaped(g.deviceCode) || !visible(g.userCode, kMaxUserCodeBytes) ||
        !pageShaped(g.verificationUri) || !pageShaped(g.verificationUriComplete) || !expires) {
        return std::nullopt;
    }
    g.expiresIn = *expires;
    g.interval = secondsIn(doc, "interval", kMaxIntervalSeconds).value_or(g.interval);
    return g;
}

} // namespace

GrantAnswer ApiClient::startDeviceGrant() {
    const HttpResponse response = post("/v1/client/device_grants", withDevice({}, config_.device));
    GrantAnswer out;
    out.status = response.status;
    if (transient(response.status) || response.status >= 400) {
        const Answer a = failure(response);
        out.kind = a.kind; // Refused, or Unreachable with the code that says why
        out.errorCode = a.errorCode;
        return out;
    }
    const auto doc =
        response.body.size() <= kMaxAnswerBytes ? detail::parseJson(response.body) : std::nullopt;
    const auto grant = doc ? readGrant(*doc) : std::nullopt;
    if (grant) {
        out.kind = Answer::Kind::Done;
        out.grant = *grant;
    } else if (doc && doc->stringMember("device_code")) {
        out.errorCode = std::string(outcome::kNotTrusted); // the API's, and not one to go by
    }
    return out;
}

Answer ApiClient::pollDeviceGrant(std::string_view deviceCode, std::int64_t nowUnix) {
    if (!secretShaped(deviceCode)) {
        Answer a = refused(HttpResponse{400, {}});
        a.errorCode = "GRANT_EXPIRED"; // nothing to poll: start again
        return a;
    }
    auto nonce = newNonce(entropy_);
    if (!nonce) {
        Answer a;
        a.kind = Answer::Kind::NoEntropy;
        return a;
    }
    const HttpResponse response =
        post("/v1/client/device_grants/poll",
             member("device_code", deviceCode) + "," + member("nonce", *nonce));
    if (transient(response.status) || response.status >= 400) {
        return failure(response);
    }
    const auto doc =
        response.body.size() <= kMaxAnswerBytes ? detail::parseJson(response.body) : std::nullopt;
    if (!doc) {
        return unreachable(response.status);
    }
    const std::string code = doc->stringMember("code").value_or("");
    if (code == "AUTHORIZATION_PENDING" || code == "SLOW_DOWN") {
        Answer a;
        a.kind = Answer::Kind::Waiting;
        a.status = response.status;
        a.errorCode = code;
        a.interval =
            secondsIn(*doc, "interval", kMaxIntervalSeconds).value_or(code == "SLOW_DOWN" ? 10 : 5);
        return a;
    }
    if (code == "ACCESS_DENIED" || code == "GRANT_EXPIRED") {
        Answer a;
        a.kind = Answer::Kind::Refused;
        a.status = response.status;
        a.errorCode = code;
        return a;
    }
    // Approved: the activation, trusted only through its token, as activate() reads it.
    return tokenAnswer(response, &*doc, {}, *nonce, nowUnix);
}

bool ApiClient::cancelDeviceGrant(std::string_view deviceCode) {
    if (!secretShaped(deviceCode)) {
        return false;
    }
    const HttpResponse response =
        post("/v1/client/device_grants/cancel", member("device_code", deviceCode));
    return response.status >= 200 && response.status < 300;
}

} // namespace afterglow
