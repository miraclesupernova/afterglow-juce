/// @file licensing_offline.cpp
/// Offline activation: the device request an air-gapped machine writes, and the licence file
/// that answers it.
#include "afterglow/licensing.hpp"
#include "afterglow/offline_file.hpp"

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
    if (ports_.lock.acquire(kLockTimeoutMs)) {
        // Added to whatever the file holds: another format's seat stays as it is.
        const StoredBlob blob = ports_.storage.read();
        auto file =
            blob.status == StoredBlob::Status::Found ? decodeLicenseCache(blob.blob) : std::nullopt;
        if (blob.status != StoredBlob::Status::Failed) {
            LicenseCache c = file ? *file : LicenseCache{};
            c.offlineRequest = pendingRequest_;
            const auto bytes = encodeLicenseCache(c);
            saved = bytes && ports_.storage.write(*bytes);
        }
        ports_.lock.release();
    }
    r.outcome.kind = Outcome::Kind::Ok;
    if (!saved) {
        r.outcome.code = std::string(outcome::kNotSaved); // this run can still import it
    }
    r.text = deviceRequestText(
        DeviceRequest{config_.productId, client_->deviceId(), pendingRequest_, config_.device});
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

} // namespace afterglow
