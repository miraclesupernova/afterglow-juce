/// @file api_client.cpp
/// Client API requests and the reading of their answers.
#include "afterglow/api_client.hpp"

#include "afterglow/version.hpp"
#include "api_wire.hpp"
#include "base64url.hpp"
#include "json.hpp"

#include <algorithm>
#include <utility>

namespace afterglow {
namespace {

using wire::failure;
using wire::idShaped;
using wire::kMaxAnswerBytes;
using wire::kNonceBytes;
using wire::licenseIdShaped;
using wire::member;
using wire::refused;
using wire::secretShaped;
using wire::transient;
using wire::unreachable;
using wire::withDevice;
using wire::withKeys;

} // namespace

std::optional<std::string> newNonce(Entropy& entropy) {
    std::uint8_t bytes[kNonceBytes];
    if (!entropy.fill(bytes, sizeof bytes)) {
        return std::nullopt;
    }
    return detail::base64urlEncode(
        std::string_view(reinterpret_cast<const char*>(bytes), sizeof bytes));
}

std::optional<std::string> newRequestId(Entropy& entropy) {
    std::uint8_t bytes[8];
    if (!entropy.fill(bytes, sizeof bytes)) {
        return std::nullopt;
    }
    static constexpr char kHex[] = "0123456789abcdef";
    std::string id = "agr_";
    for (const std::uint8_t b : bytes) {
        id += kHex[b >> 4];
        id += kHex[b & 0x0f];
    }
    return id;
}

std::string_view keyMode(std::string_view key) noexcept {
    for (const std::string_view mode : {"live", "test"}) {
        const std::string prefix = "agpk_" + std::string(mode) + "_";
        if (key.size() > prefix.size() && key.substr(0, prefix.size()) == prefix) {
            const auto rest = key.substr(prefix.size());
            const bool printable =
                std::all_of(rest.begin(), rest.end(), [](char c) { return c > 0x20 && c < 0x7F; });
            return printable ? mode : std::string_view();
        }
    }
    return {};
}

namespace {

/// The seller's own IDs, compiled in: as the console shows them today, so a mistyped one is found
/// when the plugin is built.
bool compiledId(std::string_view id, std::string_view prefix) noexcept {
    return idShaped(id, prefix) && id.size() <= 64 &&
           std::none_of(id.begin(), id.end(),
                        [](char c) { return (c >= 'A' && c <= 'Z') || c == '-'; });
}

} // namespace

bool validConfig(const ApiConfig& c) noexcept {
    return compiledId(c.accountId, "acc_") && compiledId(c.productId, "prd_") &&
           !keyMode(c.publishableKey).empty() && !c.keys.empty();
}

ApiClient::ApiClient(ApiConfig config, std::string deviceId, Transport& transport, Entropy& entropy)
    : config_(std::move(config)), deviceId_(std::move(deviceId)), transport_(transport),
      entropy_(entropy) {}

HttpResponse ApiClient::post(const std::string& path, const std::string& members,
                             const std::map<std::string, std::string>& extra) {
    HttpRequest request;
    request.method = "POST";
    request.path = path;
    request.body = "{" + member("product_id", config_.productId) + "," +
                   member("device_id", deviceId_) + (members.empty() ? "" : ",") + members + "}";
    request.headers = {{"Authorization", "Bearer " + config_.publishableKey},
                       {"Content-Type", "application/json"},
                       {"Accept", "application/json"},
                       {std::string(kSdkVersionHeader), std::string(kSdkVersion)}};
    if (auto id = newRequestId(entropy_)) {
        request.headers.emplace(kRequestIdHeader, std::move(*id));
    }
    request.headers.insert(extra.begin(), extra.end());
    return transport_.send(request);
}

Answer ApiClient::call(const std::string& path, std::string members, std::string_view licenseId,
                       bool withNonce, std::int64_t nowUnix) {
    std::string nonce;
    if (withNonce) {
        auto fresh = newNonce(entropy_);
        if (!fresh) {
            Answer a;
            a.kind = Answer::Kind::NoEntropy;
            return a;
        }
        nonce = std::move(*fresh);
        members += (members.empty() ? "" : ",") + member("nonce", nonce);
    }
    const HttpResponse response = post(path, members);
    if (transient(response.status) || response.status >= 400) {
        return failure(response);
    }
    if (!withNonce) {
        // Release and deactivate answer 204 with no body. A later server may say more, in JSON;
        // any other page with a 2xx is something in between, and the seat is still taken.
        const auto said = response.status < 300 && response.body.size() <= kMaxAnswerBytes
                              ? detail::parseJson(response.body)
                              : std::nullopt;
        const bool done =
            response.status == 204 || (said && said->type == detail::JsonValue::Type::Object);
        Answer a;
        a.kind = done ? Answer::Kind::Done : Answer::Kind::Unreachable;
        a.status = response.status;
        return a;
    }
    const auto doc =
        response.body.size() <= kMaxAnswerBytes ? detail::parseJson(response.body) : std::nullopt;
    return tokenAnswer(response, doc ? &*doc : nullptr, licenseId, nonce, nowUnix);
}

Answer ApiClient::tokenAnswer(const HttpResponse& response, const detail::JsonValue* doc,
                              std::string_view licenseId, const std::string& nonce,
                              std::int64_t nowUnix) const {
    const auto token = doc ? doc->stringMember("token") : std::nullopt;
    const Expect want{std::string(licenseId),
                      config_.productId,
                      config_.accountId,
                      std::string(keyMode(config_.publishableKey)),
                      deviceId_,
                      nonce};
    // An answer to this request is judged on the server's clock (its nonce makes it fresh), so
    // a machine whose clock is off still hears it; anything else on this machine's clock.
    const auto claims = !token          ? std::nullopt
                        : nonce.empty() ? verifyFor(*token, config_.keys, nowUnix, want)
                                        : verifyFresh(*token, config_.keys, want);
    if (!claims) {
        // With a token it is an answer, only not one this build can believe: made by a server
        // that has moved on, more often than forged. Without, it is anybody's page.
        Answer a = unreachable(response.status);
        a.errorCode = token ? std::string(outcome::kNotTrusted) : std::string();
        return a;
    }
    Answer a;
    a.kind = Answer::Kind::Token;
    a.status = response.status;
    a.token = *token;
    a.claims = *claims;
    if (licenseId.empty() && claims->valid) {
        // Activation and trial: the new seat's credential, and a licence to bind it to.
        a.credential = doc->stringMember("device_credential").value_or("");
        if (!secretShaped(a.credential) || !licenseIdShaped(claims->sub)) {
            Answer unusable = unreachable(response.status);
            unusable.errorCode = std::string(outcome::kNotTrusted);
            return unusable;
        }
    }
    return a;
}

Answer ApiClient::activate(std::string_view serial, std::int64_t nowUnix) {
    return call("/v1/client/activations",
                withKeys(withDevice(member("serial", serial), config_.device), config_.keys), {},
                true, nowUnix);
}

Answer ApiClient::migrate(std::string_view license, std::int64_t nowUnix) {
    return call(
        "/v1/client/migrations",
        withKeys(withDevice(member("license", detail::base64Encode(license)), config_.device),
                 config_.keys),
        {}, true, nowUnix);
}

Answer ApiClient::startTrial(std::string_view email, std::int64_t nowUnix,
                             const TrialOptions& options) {
    // A trial names its computer too, so the merchant's console shows more than a device ID.
    // Agreeing to news means nothing without an address to send it to.
    std::string members;
    if (!email.empty()) {
        members = member("email", email);
        if (options.news) {
            members += ",\"marketing_consent\":true";
        }
    }
    return call("/v1/client/trials", withKeys(withDevice(members, config_.device), config_.keys),
                {}, true, nowUnix);
}

Answer ApiClient::validate(std::string_view licenseId, std::string_view credential,
                           std::int64_t nowUnix) {
    if (!licenseIdShaped(licenseId)) {
        return refused(HttpResponse{400, {}});
    }
    // The credential proves this device holds the activation, so its details may be recorded
    // (a device ID alone can be observed).
    const std::string members =
        secretShaped(credential) ? member("device_credential", credential) : std::string();
    return call("/v1/client/licenses/" + std::string(licenseId) + "/validate",
                withKeys(withDevice(members, config_.device), config_.keys), licenseId, true,
                nowUnix);
}

Answer ApiClient::lease(std::string_view licenseId, std::string_view credential,
                        std::int64_t nowUnix) {
    if (!licenseIdShaped(licenseId)) {
        return refused(HttpResponse{400, {}});
    }
    // A floating plugin never validates: its lease says which keys it trusts.
    return call("/v1/client/licenses/" + std::string(licenseId) + "/leases",
                withKeys(member("device_credential", credential), config_.keys), licenseId, true,
                nowUnix);
}

Answer ApiClient::borrow(std::string_view licenseId, std::string_view credential,
                         std::int64_t seconds, std::int64_t nowUnix) {
    if (!licenseIdShaped(licenseId) || seconds < 0) {
        return refused(HttpResponse{400, {}});
    }
    std::string members = member("device_credential", credential);
    if (seconds > 0) {
        members += ",\"duration_seconds\":" + std::to_string(seconds);
    }
    return call("/v1/client/licenses/" + std::string(licenseId) + "/borrow",
                withKeys(members, config_.keys), licenseId, true, nowUnix);
}

Answer ApiClient::release(std::string_view licenseId, std::string_view credential) {
    if (!licenseIdShaped(licenseId)) {
        return refused(HttpResponse{400, {}});
    }
    return call("/v1/client/licenses/" + std::string(licenseId) + "/release",
                member("device_credential", credential), licenseId, false, 0);
}

Answer ApiClient::deactivate(std::string_view licenseId, std::string_view credential) {
    if (!licenseIdShaped(licenseId)) {
        return refused(HttpResponse{400, {}});
    }
    return call("/v1/client/licenses/" + std::string(licenseId) + "/deactivate",
                member("device_credential", credential), licenseId, false, 0);
}

} // namespace afterglow
