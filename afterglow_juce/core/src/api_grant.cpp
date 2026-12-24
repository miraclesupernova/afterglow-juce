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
using wire::member;
using wire::pageShaped;
using wire::refused;
using wire::transient;
using wire::unreachable;
using wire::withDevice;

/// "agdg_" and 32 base32 symbols: the server's device code.
bool deviceCodeShaped(std::string_view c) {
    if (c.size() != 37 || c.substr(0, 5) != "agdg_") {
        return false;
    }
    return std::all_of(c.begin() + 5, c.end(), [](char ch) {
        return (ch >= 'a' && ch <= 'z') || (ch >= '2' && ch <= '7');
    });
}

/// "KQ7-4MX": 3, a dash, 3, from 2-9 and A-Z without I and O.
bool userCodeShaped(std::string_view c) {
    if (c.size() != 7 || c[3] != '-') {
        return false;
    }
    for (std::size_t i = 0; i < c.size(); ++i) {
        const char ch = c[i];
        const bool ok =
            (ch >= '2' && ch <= '9') || (ch >= 'A' && ch <= 'Z' && ch != 'I' && ch != 'O');
        if (i != 3 && !ok) {
            return false;
        }
    }
    return true;
}

/// A number member within [lo, hi], or nothing.
std::optional<std::int64_t> numberIn(const detail::JsonValue& doc, std::string_view key,
                                     std::int64_t lo, std::int64_t hi) {
    const auto* v = doc.member(key);
    if (v == nullptr || v->type != detail::JsonValue::Type::Number || v->text.empty() ||
        v->text.size() > 9 ||
        !std::all_of(v->text.begin(), v->text.end(), [](char c) { return c >= '0' && c <= '9'; })) {
        return std::nullopt;
    }
    const std::int64_t n = std::stoll(v->text);
    return n >= lo && n <= hi ? std::optional<std::int64_t>(n) : std::nullopt;
}

/// The grant in a 200, checked field by field: a garbled one is unreachable, not shown.
std::optional<DeviceGrant> readGrant(const detail::JsonValue& doc) {
    DeviceGrant g;
    g.deviceCode = doc.stringMember("device_code").value_or("");
    g.userCode = doc.stringMember("user_code").value_or("");
    g.verificationUri = doc.stringMember("verification_uri").value_or("");
    g.verificationUriComplete = doc.stringMember("verification_uri_complete").value_or("");
    const auto expires = numberIn(doc, "expires_in", 1, 3600);
    const auto interval = numberIn(doc, "interval", 1, 300);
    if (!deviceCodeShaped(g.deviceCode) || !userCodeShaped(g.userCode) ||
        !pageShaped(g.verificationUri) || !pageShaped(g.verificationUriComplete) ||
        g.verificationUriComplete.compare(0, g.verificationUri.size(), g.verificationUri) != 0 ||
        !expires || !interval) {
        return std::nullopt;
    }
    g.expiresIn = *expires;
    g.interval = *interval;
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
    }
    return out;
}

Answer ApiClient::pollDeviceGrant(std::string_view deviceCode, std::int64_t nowUnix) {
    if (!deviceCodeShaped(deviceCode)) {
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
        a.interval = numberIn(*doc, "interval", 1, 300).value_or(code == "SLOW_DOWN" ? 10 : 5);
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
    Answer a = tokenAnswer(response, &*doc, {}, *nonce, nowUnix);
    if (a.kind == Answer::Kind::Unreachable && doc->stringMember("token")) {
        a.errorCode = std::string(wire::kTokenNotTrusted);
    }
    return a;
}

bool ApiClient::cancelDeviceGrant(std::string_view deviceCode) {
    if (!deviceCodeShaped(deviceCode)) {
        return false;
    }
    const HttpResponse response =
        post("/v1/client/device_grants/cancel", member("device_code", deviceCode));
    return response.status >= 200 && response.status < 300;
}

} // namespace afterglow
