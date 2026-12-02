/// @file fake_api.cpp
/// The fake client API's routes and its token signing.
#include "fake_api.hpp"

#include "afterglow/fingerprint.hpp"
#include "afterglow/offline_file.hpp"
#include "base64url.hpp"
#include "json.hpp"

#include <algorithm>
#include <ctime>
#include <stdexcept>

extern "C" {
#include "monocypher-ed25519.h"
}

namespace afterglow::test {
namespace {

constexpr const char* kAccount = "acc_01jdq8m5x3t0b6s8m4w2c9v7ra";
constexpr const char* kProduct = "prd_01jdq8m5x3t0b6s8m4w2c9v7ra";
constexpr const char* kKid = "sgk_test_1";
constexpr std::int64_t kDenialSeconds = 60 * 60;

std::string q(const std::string& s) {
    return detail::jsonQuote(s);
}

HttpResponse error(int status, const std::string& code) {
    return {status, R"({"error":{"type":"auth","code":")" + code + R"(","message":"no"}})"};
}

} // namespace

std::string deviceIdFor(const std::string& machineId) {
    return *deviceId(kAccount, "macos", machineId);
}

FakeApi::FakeApi(const FakeClock& serverClock) : clock_(serverClock) {
    std::uint8_t seed[32];
    for (int i = 0; i < 32; ++i) {
        seed[i] = static_cast<std::uint8_t>(i * 3 + 1);
    }
    afterglow_crypto_ed25519_key_pair(secret_, public_, seed);
}

ApiConfig FakeApi::config() const {
    PublicKey key;
    key.id = kKid;
    std::copy(std::begin(public_), std::end(public_), key.key.begin());
    return ApiConfig{kAccount, kProduct, "agpk_test_fake", {key}, {}};
}

FakeLicense& FakeApi::addLicense(const std::string& serial, bool floating) {
    FakeLicense l;
    l.id =
        "lic_01jdq8m5x3t0b6s8m4w2c9v7r" + std::string(1, static_cast<char>('a' + licenses_.size()));
    l.serial = serial;
    l.floating = floating;
    licenses_.push_back(l);
    return licenses_.back();
}

FakeLicense& FakeApi::license(const std::string& id) {
    for (auto& l : licenses_) {
        if (l.id == id) {
            return l;
        }
    }
    throw std::out_of_range(id);
}

int FakeApi::calls(const std::string& suffix) const {
    return static_cast<int>(std::count_if(requests_.begin(), requests_.end(), [&](const auto& r) {
        return r.path.size() >= suffix.size() &&
               r.path.compare(r.path.size() - suffix.size(), suffix.size(), suffix) == 0;
    }));
}

std::string FakeApi::sign(const std::string& payload) const {
    const std::string signingInput =
        detail::base64urlEncode(std::string(R"({"alg":"EdDSA","kid":")") + kKid +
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

int FakeApi::leasesHeldByOthers(const std::string& licenseId, const std::string& device) const {
    int held = 0;
    if (const auto it = seats_.find(licenseId); it != seats_.end()) {
        for (const auto& [dev, seat] : it->second) {
            held += dev != device && seat.leaseUntil > clock_.nowUnixSeconds() ? 1 : 0;
        }
    }
    return held;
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
    std::string p = "{\"iss\":\"afterglow\",\"sub\":" + q(sub) + ",\"prd\":" + q(kProduct) +
                    ",\"aud\":" + q(kAccount) + ",\"mode\":\"test\",\"dev\":" + q(r.device) +
                    ",\"nonce\":" + q(r.nonce) + ",\"valid\":" + (valid ? "true" : "false") +
                    ",\"code\":" + q(code) + ",\"iat\":" + std::to_string(now) +
                    ",\"validated_at\":" + std::to_string(now) + ",\"exp\":" + std::to_string(exp);
    if (valid && leaseUntil != 0) {
        p += ",\"lease_until\":" + std::to_string(leaseUntil);
    }
    if (l != nullptr && l->trial) {
        p += ",\"trial\":true";
    }
    if (valid && offlineUntil != 0) {
        p += ",\"offline\":true";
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

HttpResponse FakeApi::send(const HttpRequest& http) {
    requests_.push_back(http);
    if (down) {
        return {0, {}};
    }
    const auto doc = detail::parseJson(http.body);
    if (!doc || http.method != "POST" || http.headers.count("Authorization") == 0 ||
        doc->stringMember("product_id") != std::optional<std::string>(kProduct)) {
        return error(400, "INVALID_REQUEST");
    }
    Request r;
    r.device = doc->stringMember("device_id").value_or("");
    r.nonce = doc->stringMember("nonce").value_or("");
    r.credential = doc->stringMember("device_credential").value_or("");
    r.serial = doc->stringMember("serial").value_or("");
    r.deviceCode = doc->stringMember("device_code").value_or("");
    if (const auto* d = doc->member("duration_seconds")) {
        r.duration = std::stoll(d->text);
    }
    const std::string& path = http.path;
    if (path == "/v1/client/activations") {
        return activate(r);
    }
    if (path == "/v1/client/trials") {
        return trial(r);
    }
    if (path == "/v1/client/device_grants") {
        return startGrant(r);
    }
    if (path == "/v1/client/device_grants/poll") {
        return pollGrant(r);
    }
    if (path == "/v1/client/device_grants/cancel") {
        return cancelGrant(r);
    }
    const std::string prefix = "/v1/client/licenses/";
    const auto slash = path.find('/', prefix.size());
    if (path.compare(0, prefix.size(), prefix) != 0 || slash == std::string::npos) {
        return error(404, "NOT_FOUND");
    }
    r.licenseId = path.substr(prefix.size(), slash - prefix.size());
    const std::string action = path.substr(slash + 1);
    if (action == "updates") {
        return {200, updatesBody};
    }
    if (action == "validate") {
        return validate(r);
    }
    if (action == "leases" || action == "borrow") {
        return lease(r, action == "borrow");
    }
    if (action == "release" || action == "deactivate") {
        return release(r, action == "deactivate");
    }
    return error(404, "NOT_FOUND");
}

HttpResponse FakeApi::activate(const Request& r) {
    const auto it = std::find_if(licenses_.begin(), licenses_.end(),
                                 [&](const auto& l) { return l.serial == r.serial; });
    if (it == licenses_.end()) {
        return answer(r, "", "NOT_FOUND", nullptr, 0);
    }
    const FakeLicense& l = *it;
    auto& devices = seats_[l.id];
    if (l.code != "VALID") {
        return answer(r, l.id, l.code, &l, 0);
    }
    if (devices.count(r.device) == 0 && static_cast<int>(devices.size()) >= l.maxActivations) {
        return answer(r, l.id, "TOO_MANY_ACTIVATIONS", &l, 0);
    }
    if (l.floating && leasesHeldByOthers(l.id, r.device) >= l.seats) {
        return answer(r, l.id, "NO_SEATS_AVAILABLE", &l, 0);
    }
    Seat& seat = devices[r.device];
    seat.credential = newCredential(); // a second activation rotates the credential
    if (l.floating) {
        seat.leaseUntil = std::max(seat.leaseUntil, clock_.nowUnixSeconds() + l.leaseSeconds);
    }
    return answer(r, l.id, "VALID", &l, seat.leaseUntil, seat.credential);
}

std::string FakeApi::offlineLicenseFile(const std::string& serial, const std::string& request,
                                        std::int64_t seconds) {
    const auto req = parseDeviceRequest(request);
    const auto it = std::find_if(licenses_.begin(), licenses_.end(),
                                 [&](const auto& l) { return l.serial == serial; });
    if (!req || it == licenses_.end()) {
        return {};
    }
    Request r;
    r.device = req->deviceId;
    r.nonce = req->nonce;
    Seat& seat = seats_[it->id][r.device];
    seat.credential = newCredential();
    const std::int64_t until = clock_.nowUnixSeconds() + (seconds > 0 ? seconds : kGrace);
    const std::string t = token(r, it->id, "VALID", &*it, 0, seconds > 0 ? until : 0);
    char expires[32];
    const std::time_t tt = static_cast<std::time_t>(until);
    std::strftime(expires, sizeof expires, "%Y-%m-%dT%H:%M:%SZ", std::gmtime(&tt));
    std::string out = "-----BEGIN AFTERGLOW LICENSE-----\nVersion: 1\nLicense: " + it->id +
                      "\nProduct: " + req->productId + "\nDevice: " + r.device +
                      "\nExpires: " + expires + "\nCredential: " + seat.credential + "\n\n";
    for (std::size_t at = 0; at < t.size(); at += 64) {
        out += t.substr(at, 64) + "\n";
    }
    return out + "-----END AFTERGLOW LICENSE-----\n";
}

HttpResponse FakeApi::trial(const Request& r) {
    if (!trialOffered) {
        return answer(r, "", "NOT_FOUND", nullptr, 0);
    }
    auto it = trials_.find(r.device);
    if (it == trials_.end()) {
        FakeLicense& l = addLicense("trial-" + r.device);
        l.trial = true;
        l.expiresAt = clock_.nowUnixSeconds() + trialSeconds;
        it = trials_.emplace(r.device, l.id).first;
    }
    const FakeLicense& l = license(it->second);
    if (l.expiresAt <= clock_.nowUnixSeconds()) {
        return answer(r, l.id, "TRIAL_USED", &l, 0);
    }
    Seat& seat = seats_[l.id][r.device];
    seat.credential = newCredential();
    return answer(r, l.id, "VALID", &l, 0, seat.credential);
}

HttpResponse FakeApi::validate(const Request& r) {
    const auto it = std::find_if(licenses_.begin(), licenses_.end(),
                                 [&](const auto& l) { return l.id == r.licenseId; });
    if (it == licenses_.end()) {
        return answer(r, r.licenseId, "NOT_FOUND", nullptr, 0);
    }
    const FakeLicense& l = *it;
    const auto& devices = seats_[l.id];
    const auto seat = devices.find(r.device);
    if (seat == devices.end()) {
        return answer(r, l.id, "NOT_ACTIVATED", &l, 0);
    }
    if (l.code != "VALID") {
        return answer(r, l.id, l.code, &l, 0);
    }
    if (l.expiresAt != 0 && l.expiresAt <= clock_.nowUnixSeconds()) {
        return answer(r, l.id, "EXPIRED", &l, 0);
    }
    return answer(r, l.id, "VALID", &l, 0);
}

HttpResponse FakeApi::lease(const Request& r, bool borrow) {
    const auto it = std::find_if(licenses_.begin(), licenses_.end(),
                                 [&](const auto& l) { return l.id == r.licenseId; });
    if (it == licenses_.end()) {
        return answer(r, r.licenseId, "NOT_FOUND", nullptr, 0);
    }
    const FakeLicense& l = *it;
    auto& devices = seats_[l.id];
    const auto seat = devices.find(r.device);
    if (seat == devices.end() || seat->second.credential != r.credential) {
        return answer(r, l.id, "NOT_ACTIVATED", &l, 0);
    }
    if (l.code != "VALID") {
        return answer(r, l.id, l.code, &l, 0);
    }
    if (leasesHeldByOthers(l.id, r.device) >= l.seats) {
        return answer(r, l.id, "NO_SEATS_AVAILABLE", &l, 0);
    }
    const std::int64_t now = clock_.nowUnixSeconds();
    const std::int64_t length = borrow ? (r.duration > 0 ? r.duration : kGrace) : l.leaseSeconds;
    seat->second.leaseUntil = std::max(seat->second.leaseUntil, now + length);
    return answer(r, l.id, "VALID", &l, seat->second.leaseUntil);
}

HttpResponse FakeApi::release(const Request& r, bool deactivate) {
    auto& devices = seats_[r.licenseId];
    const auto seat = devices.find(r.device);
    if (seat == devices.end() || seat->second.credential != r.credential) {
        return error(401, "DEVICE_CREDENTIAL_INVALID");
    }
    if (deactivate) {
        devices.erase(seat);
    } else {
        seat->second.leaseUntil = 0;
    }
    return {204, {}};
}

} // namespace afterglow::test
