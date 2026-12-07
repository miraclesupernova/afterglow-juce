// LicenseController's updates: the daily check, the beta opt-in, skipping a version and the
// installer's download. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {

void LicenseController::checkUpdatesWhenDue(Licensing& l) {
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

void LicenseController::setBetaUpdates(bool on) {
    enqueue(Action::BetaUpdates, [this, on](Licensing&, std::int64_t) {
        Outcome out;
        if (!backend_->setBetaUpdates(on)) {
            out.kind = Outcome::Kind::Failed;
            out.code = kPreferenceNotSaved;
            return out;
        }
        if (betaUpdates_ != on) {
            // The other channel's answer is not this one's: drop it and ask again now.
            betaUpdates_ = on;
            update_.reset();
            nextUpdateCheck_ = 0;
        }
        return out;
    });
}

void LicenseController::downloadUpdate() {
    JUCE_ASSERT_MESSAGE_THREAD
    const auto& u = view_.update;
    if (!u || u->kind != UpdateCheck::Kind::Available || !u->update || !u->update->installer) {
        return;
    }
    enqueue(Action::Download, [this, version = u->update->version,
                               id = u->update->installer->id](Licensing& l, std::int64_t) {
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
    });
}

void LicenseController::cancelDownload() {
    download_->cancel();
}

void LicenseController::skipUpdate() {
    JUCE_ASSERT_MESSAGE_THREAD
    const auto& u = view_.update;
    if (!u) {
        return;
    }
    // The version on screen: the update, or the upgrade the licence doesn't cover.
    const auto& offer = u->kind == UpdateCheck::Kind::Available ? u->update : u->newest;
    if (!offer) {
        return;
    }
    enqueue(Action::SkipUpdate, [this, version = offer->version](Licensing&, std::int64_t) {
        Outcome out;
        if (!backend_->setSkippedVersion(version)) {
            out.kind = Outcome::Kind::Failed;
            out.code = kPreferenceNotSaved;
            return out;
        }
        skippedVersion_ = version;
        out.kind = Outcome::Kind::Ok;
        return out;
    });
}

void LicenseController::downloadChanged() {
    juce::MessageManager::callAsync([self = juce::WeakReference<LicenseController>(this)] {
        if (auto* c = self.get(); c != nullptr && c->download_ != nullptr) {
            c->view_.download = c->download_->state();
            c->sendChangeMessage();
        }
    });
}

} // namespace afterglow::juce_adapter
