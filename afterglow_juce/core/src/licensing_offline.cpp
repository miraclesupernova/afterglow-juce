/// @file licensing_offline.cpp
/// Offline activation: the device request an air-gapped machine writes, and the licence file
/// that answers it.
#include "afterglow/clock_guard.hpp"
#include "afterglow/licensing.hpp"
#include "afterglow/offline_file.hpp"
#include "afterglow/version.hpp"
#include "licensing_events.hpp"

namespace afterglow {

OfflineRequest Licensing::offlineRequest(std::int64_t nowMs) {
    (void)nowMs;
    OfflineRequest r;
    r.outcome.kind = Outcome::Kind::Failed;
    r.outcome.transition.next = snapshot_;
    if (!validConfig(config_) || !ensureClient()) {
        r.outcome.code =
            std::string(validConfig(config_) ? outcome::kNoDeviceId : outcome::kBadConfig);
        return r;
    }
    auto nonce = newNonce(ports_.entropy);
    if (!nonce) {
        r.outcome.code = std::string(outcome::kNoEntropy);
        return r;
    }
    pendingRequest_ = *nonce;
    bool saved = false;
    if (ports_.lock.acquire(lockWaitMs_)) {
        // Added to whatever the file holds: another format's seat stays as it is.
        const StoredBlob blob = ports_.storage.read();
        auto file =
            blob.status == StoredBlob::Status::Found ? decodeLicenseCache(blob.blob) : std::nullopt;
        // A newer SDK's file holds a licence this one can't read: never written over for a request.
        const bool newer =
            blob.status == StoredBlob::Status::Found && !file && newerLicenseCache(blob.blob);
        if (file && !removeOwed_.empty() && file->credential == removeOwed_) {
            file.reset(); // a seat given back, whose file is still to be removed
        }
        if (blob.status != StoredBlob::Status::Failed && !newer) {
            LicenseCache c = file ? *file : LicenseCache{};
            c.offlineRequest = pendingRequest_;
            const auto bytes = encodeLicenseCache(c);
            saved = bytes && ports_.storage.write(*bytes);
            if (saved) {
                removeOwed_.clear();
            }
        }
        ports_.lock.release();
    }
    r.outcome.kind = Outcome::Kind::Ok;
    if (!saved) {
        r.outcome.code = std::string(outcome::kNotSaved); // this run can still import it
    }
    r.text =
        deviceRequestText(DeviceRequest{config_.productId, client_->deviceId(), pendingRequest_,
                                        config_.device, std::string(kSdkVersion)});
    return r;
}

Outcome Licensing::importLicenseFile(std::string_view text, std::int64_t nowMs) {
    Outcome out;
    out.transition.next = snapshot_;
    out.kind = Outcome::Kind::Failed;
    if (!ensureClient()) {
        out.code = std::string(validConfig(config_) ? outcome::kNoDeviceId : outcome::kBadConfig);
        return out;
    }
    const auto file = parseLicenseFile(text);
    if (!file) {
        out.code = std::string(outcome::kFileInvalid);
        return out;
    }
    // The request may have come from another format: the file's nonce is the latest.
    std::vector<std::string> nonces;
    const StoredBlob blob = ports_.storage.read();
    if (const auto stored =
            blob.status == StoredBlob::Status::Found ? decodeLicenseCache(blob.blob) : std::nullopt;
        stored && !stored->offlineRequest.empty()) {
        nonces.push_back(stored->offlineRequest);
    }
    if (!pendingRequest_.empty()) {
        nonces.push_back(pendingRequest_);
    }
    if (nonces.empty()) {
        out.code = std::string(outcome::kNoRequest);
        return out;
    }
    const std::int64_t now = ports_.clock.nowUnixSeconds();
    for (const auto& nonce : nonces) {
        const Expect want{{},
                          config_.productId,
                          config_.accountId,
                          std::string(keyMode(config_.publishableKey)),
                          client_->deviceId(),
                          nonce};
        const auto claims = verifyFor(file->token, config_.keys, now, want);
        if (claims && claims->valid && claims->code == "VALID" && claims->offline) {
            Answer a;
            a.kind = Answer::Kind::Token;
            a.token = file->token;
            a.claims = *claims;
            a.credential = file->credential;
            pendingRequest_.clear();                  // answered: a file is used once
            answer(Op::Activate, a, now, nowMs, out); // offline: no skew is measured
            return out;
        }
    }
    out.code = std::string(outcome::kFileInvalid);
    return out;
}

bool Licensing::importedElsewhere(const std::optional<Claims>& held) const noexcept {
    if (!claims_ || !claims_->offline || !detail::isValid(*claims_)) {
        return false;
    }
    if (held && held->sub == claims_->sub && held->validatedAt >= claims_->validatedAt) {
        return false; // an old file put back: what the server has said since stands
    }
    return checkClock(serverNow(), highWater_, detail::guardedIat(claims_)) == ClockCheck::Ok;
}

} // namespace afterglow
