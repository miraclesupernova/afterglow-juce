// LicenseWorker's updates: the daily check, the beta opt-in, skipping a version and the
// installer's download. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter::detail {

void LicenseWorker::checkUpdatesWhenDue(Licensing& l) {
    constexpr std::int64_t kDaily = std::int64_t{24} * 60 * 60;
    constexpr std::int64_t kRetry = std::int64_t{60} * 60;
    if (l.licenseId() != updateFor_) {
        // Another licence (or none): its offer is not this one's; ask again for the new one.
        updateFor_ = l.licenseId();
        nextUpdateCheck_ = 0;
        if (update_) {
            update_.reset();
            publish(l, nullptr);
        }
    }
    const std::int64_t now = backend_->clock().nowUnixSeconds();
    if (now < nextUpdateCheck_ || !allowsNewSession(l.snapshot())) {
        return; // not due, or no licence in use to ask about
    }
    UpdateCheck answer = l.checkForUpdates(betaUpdates_ ? "beta" : "");
    // Unreachable: offline or the server is down; ask again within the hour.
    nextUpdateCheck_ = now + (answer.kind == UpdateCheck::Kind::Unreachable ? kRetry : kDaily);
    if (answer.kind != UpdateCheck::Kind::Unreachable) {
        update_ = std::move(answer);
        publish(l, nullptr);
    }
}

Outcome LicenseWorker::setBetaUpdates(bool on) {
    Outcome out;
    if (!backend_->setBetaUpdates(on)) {
        out.kind = Outcome::Kind::Failed;
        out.code = LicenseController::kPreferenceNotSaved;
        return out;
    }
    if (betaUpdates_ != on) {
        // The other channel's answer is not this one's: drop it and ask again now.
        betaUpdates_ = on;
        update_.reset();
        nextUpdateCheck_ = 0;
    }
    out.kind = Outcome::Kind::Ok;
    return out;
}

Outcome LicenseWorker::skipVersion(const std::string& version) {
    Outcome out;
    if (!backend_->setSkippedVersion(version)) {
        out.kind = Outcome::Kind::Failed;
        out.code = LicenseController::kPreferenceNotSaved;
        return out;
    }
    skippedVersion_ = version;
    out.kind = Outcome::Kind::Ok;
    return out;
}

Outcome LicenseWorker::fetchUpdate(Licensing& l, const std::string& version,
                                   const std::string& id) {
    if (download_->begin(version)) {
        DownloadLink link = l.downloadLink(id);
        if (link.kind == DownloadLink::Kind::Ready) {
            download_->start(std::move(link));
        } else {
            // A refusal says why (NO_SEAT, RELEASE_NOT_COVERED); no answer is an interruption.
            const bool refused =
                link.kind == DownloadLink::Kind::Refused && !link.errorCode.empty();
            download_->fail(refused ? link.errorCode : UpdateDownload::kInterrupted);
        }
    }
    return Outcome{};
}

DownloadView LicenseWorker::download() const {
    const std::lock_guard<std::mutex> lock(ownedMutex_);
    return download_ ? download_->state() : DownloadView{};
}

void LicenseWorker::cancelDownload() {
    const std::lock_guard<std::mutex> lock(ownedMutex_);
    if (download_) {
        download_->cancel();
    }
}

void LicenseWorker::downloadChanged() {
    Link::post(controller_, [](LicenseController& c) { c.showDownload(); });
}

} // namespace afterglow::juce_adapter::detail
