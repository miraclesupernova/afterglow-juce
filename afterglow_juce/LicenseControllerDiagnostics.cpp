// LicenseController's diagnostics: what it notes of each outcome, the report support reads, and
// the lines the seller's own log gets. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {

void LicenseController::note(const Outcome& out) {
    if (out.transition.showNotice) {
        notices_.fetch_add(1, std::memory_order_acq_rel);
    }
    if (out.code == outcome::kUnreadable || out.code == outcome::kNotSaved) {
        storageFailure_ = out.code;
        storageFailureAt_ = backend_->clock().nowUnixSeconds();
    }
}

Diagnostics LicenseController::diagnose(const Licensing& l) {
    Diagnostics d;
    callsShown_ = backend_->callsMade(); // before the facts: a call between is shown next time
    d.facts = backend_->diagnosticsFacts();
    d.device = device_;
    d.config = l.config();
    d.migrationSettled = migrationSettled_;
    d.unsaved = l.unsaved();
    d.storageFailure = storageFailure_;
    d.storageFailureAtUnix = storageFailureAt_;
    d.utcOffsetSeconds = juce::Time::getCurrentTime().getUTCOffsetSeconds();
    return d;
}

void LicenseController::emitDiagnostics(const View& v) {
    if (!hasSink_) {
        return;
    }
    juce::StringArray fresh;
    const auto& calls = v.diagnostics.facts.calls; // newest first
    for (auto it = calls.rbegin(); it != calls.rend(); ++it) {
        if (it->seq > callsLogged_) {
            fresh.add(callLine(*it));
            callsLogged_ = it->seq;
        }
    }
    if (stateLogged_ != v.snapshot.state) {
        fresh.add(stateLine(v.nowUnix, stateLogged_, v.snapshot.state,
                            v.claims ? v.claims->code : std::string()));
        stateLogged_ = v.snapshot.state;
    }
    if (fresh.isEmpty()) {
        return;
    }
    juce::MessageManager::callAsync(
        [self = juce::WeakReference<LicenseController>(this), lines = std::move(fresh)] {
            auto* c = self.get();
            for (const auto& line : lines) {
                if (c == nullptr || !c->sink_) {
                    return;
                }
                try {
                    c->sink_(line);
                } catch (...) { // the seller's logger: a throw turns the sink off for this run
                    c->sink_ = nullptr;
                }
            }
        });
}

juce::String LicenseController::diagnostics() const {
    JUCE_ASSERT_MESSAGE_THREAD
    return diagnosticsReport(view_, juce::Time::currentTimeMillis() / 1000);
}

} // namespace afterglow::juce_adapter
