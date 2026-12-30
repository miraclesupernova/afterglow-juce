/// @file fake_api.cpp
/// The fake client API's routes.
#include "fake_api.hpp"

#include "afterglow/coverage.hpp"
#include "afterglow/feedback.hpp"
#include "afterglow/fingerprint.hpp"
#include "afterglow/offline_file.hpp"
#include "afterglow/serial.hpp"
#include "base64url.hpp"
#include "json.hpp"

#include <algorithm>
#include <ctime>
#include <stdexcept>
#include <utility>

extern "C" {
#include "monocypher-ed25519.h"
}

namespace afterglow::test {
namespace {

HttpResponse error(int status, const std::string& code) {
    return apiError(status, code);
}

} // namespace

std::string deviceIdFor(const std::string& machineId) {
    return *deviceId(kFakeAccount, "macos", machineId);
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
    key.id = kFakeKid;
    std::copy(std::begin(public_), std::end(public_), key.key.begin());
    return ApiConfig{kFakeAccount, kFakeProduct, kFakeKey, {key}, {}};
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
    const std::lock_guard<std::recursive_mutex> lock(m_);
    return static_cast<int>(std::count_if(requests_.begin(), requests_.end(), [&](const auto& r) {
        return r.path.size() >= suffix.size() &&
               r.path.compare(r.path.size() - suffix.size(), suffix.size(), suffix) == 0;
    }));
}

HttpResponse FakeApi::send(const HttpRequest& http) {
    const std::lock_guard<std::recursive_mutex> lock(m_);
    if (std::exchange(loseAnswer, false)) {
        (void)send(http);
        return {0, {}};
    }
    requests_.push_back(http);
    if (down) {
        return {0, {}};
    }
    if (inTheWay) {
        return *inTheWay;
    }
    const auto doc = detail::parseJson(http.body);
    if (auto refusal = gate(http, doc ? &*doc : nullptr)) {
        return *refusal;
    }
    Request r;
    r.device = doc->stringMember("device_id").value_or("");
    r.nonce = doc->stringMember("nonce").value_or("");
    r.credential = doc->stringMember("device_credential").value_or("");
    r.serial = doc->stringMember("serial").value_or("");
    r.deviceCode = doc->stringMember("device_code").value_or("");
    r.email = doc->stringMember("email").value_or("");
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
    if (path == "/v1/client/migrations") {
        return migrate(r, doc->stringMember("license").value_or(""));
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
        // As the server reads the plugin's version: a release version, or a 422.
        if (!versionMajor(doc->stringMember("version").value_or(""))) {
            return error(422, "INVALID_UPDATE_QUERY");
        }
        return {200, updatesBody};
    }
    if (action.compare(0, 10, "downloads/") == 0 && action.size() > 15 &&
        action.compare(action.size() - 5, 5, "/link") == 0) {
        const auto header = http.headers.find("Afterglow-Device-Credential");
        const auto seats = seats_.find(r.licenseId);
        const bool seat = header != http.headers.end() && seats != seats_.end() &&
                          seats->second.count(r.device) != 0 &&
                          seats->second.at(r.device).credential == header->second;
        if (!seat || !linkRefusal.empty()) {
            return error(403, seat ? linkRefusal : "NO_SEAT");
        }
        return {200, linkBody};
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

HttpResponse FakeApi::migrate(Request r, const std::string& license) {
    // Standard base64, padded, as the server's strict decoder takes it.
    std::string url = license;
    std::size_t pad = 0;
    while (!url.empty() && url.back() == '=') {
        url.pop_back();
        ++pad;
    }
    for (char& c : url) {
        c = c == '+' ? '-' : c == '/' ? '_' : c == '-' || c == '_' ? '!' : c;
    }
    const auto bytes = detail::base64urlDecode(url);
    if (!bytes || license.size() % 4 != 0 || pad > 2 || bytes->empty() ||
        bytes->size() > kMaxLegacyLicenseBytes) {
        return error(422, "LEGACY_LICENSE_ENCODING");
    }
    lastLegacyFile = *bytes;
    const auto it = legacyFiles.find(*bytes);
    if (it == legacyFiles.end()) {
        return answer(r, "", "NOT_FOUND", nullptr, 0);
    }
    r.serial = it->second;
    return activate(r);
}

HttpResponse FakeApi::activate(const Request& r) {
    // As the server: nothing typed, more than its 128 characters, or an Afterglow serial whose
    // check symbol is wrong, are errors; any other serial it doesn't know is a signed NOT_FOUND.
    const ParsedSerial serial = parseSerial(r.serial);
    if (serial.error == SerialError::Empty) {
        return error(422, "SERIAL_EMPTY");
    }
    if (characterCount(r.serial) > 128) {
        return error(422, "INVALID_REQUEST");
    }
    if (!serial.ok()) {
        return error(422, "SERIAL_MALFORMED");
    }
    if (!denyWith.empty()) {
        return answer(r, "", denyWith, nullptr, 0);
    }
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

HttpResponse FakeApi::trial(const Request& r) {
    if (!r.email.empty() && !plainAddress(r.email)) {
        return error(422, "EMAIL_INVALID");
    }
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
    // As the server: what is wrong with the licence comes before the computer's seat.
    if (l.code != "VALID") {
        return answer(r, l.id, l.code, &l, 0);
    }
    if (l.expiresAt != 0 && l.expiresAt <= clock_.nowUnixSeconds()) {
        return answer(r, l.id, "EXPIRED", &l, 0);
    }
    if (seats_[l.id].count(r.device) == 0) {
        return answer(r, l.id, "NOT_ACTIVATED", &l, 0);
    }
    return answer(r, l.id, "VALID", &l, 0);
}

} // namespace afterglow::test
