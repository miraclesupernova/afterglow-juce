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
    requestOwed_ = true;
    if (ports_.lock.acquire(lockWaitMs_)) {
        // Added to whatever the file holds: another format's seat stays as it is.
        const StoredBlob blob = ports_.storage.read();
        auto file =
            blob.status == StoredBlob::Result::Found ? decodeLicenseCache(blob.blob) : std::nullopt;
        // A newer SDK's file holds a licence this one can't read: never written over for a request.
        const bool newer =
            blob.status == StoredBlob::Result::Found && !file && newerLicenseCache(blob.blob);
        if (file && !removeOwed_.empty() && file->credential == removeOwed_) {
            file.reset(); // a seat given back, whose file is still to be removed
        }
        if (blob.status != StoredBlob::Result::Failed && !newer) {
            // Over a spoilt file goes what is in hand: with the request alone, every format
            // would take this computer for deactivated.
            LicenseCache c = file ? *file : LicenseCache{};
            if (blob.status == StoredBlob::Result::Found && !file && removeOwed_.empty()) {
                c = inHand();
            }
            c.offlineRequest = pendingRequest_;
            const auto bytes = encodeLicenseCache(c);
            if (bytes && ports_.storage.write(*bytes)) {
                requestOwed_ = false;
                removeOwed_.clear();
            }
        }
        ports_.lock.release();
    }
    r.outcome.kind = Outcome::Kind::Ok;
    if (requestOwed_) {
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
    // The latest request counts, whichever format made it: the file's, or this object's that
    // the file never got (whether another format made one after it can't be told).
    std::vector<std::string> nonces;
    const StoredBlob blob = ports_.storage.read();
    const auto stored =
        blob.status == StoredBlob::Result::Found ? decodeLicenseCache(blob.blob) : std::nullopt;
    if (stored && !stored->offlineRequest.empty()) {
        nonces.push_back(stored->offlineRequest);
    }
    if (!pendingRequest_.empty() && (requestOwed_ || !stored)) {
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
            // A file is used once: taking the seat drops the request. Offline, no skew is measured.
            answer(Op::Activate, a, now, nowMs, out);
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
