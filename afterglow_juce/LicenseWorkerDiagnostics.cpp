// LicenseWorker's diagnostics: what it notes of each outcome, the report support reads, and
// the lines the seller's own log gets. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter::detail {

void LicenseWorker::note(const Outcome& out) {
    if (out.transition.showNotice) {
        notices_.fetch_add(1, std::memory_order_acq_rel);
    }
    if (out.code == outcome::kUnreadable || out.code == outcome::kNotSaved) {
        storageFailure_ = out.code;
        storageFailureAt_ = backend_->clock().nowUnixSeconds();
    }
}

Diagnostics LicenseWorker::diagnose(const Licensing& l) {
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

void LicenseWorker::emitDiagnostics(const View& v) {
    if (sink_ == nullptr) {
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
    // Not over the link's post(): the seller's logger must not hold a closing host up.
    juce::MessageManager::callAsync(
        [controller = controller_, sink = sink_, lines = std::move(fresh)] {
            for (const auto& line : lines) {
                if (!controller->open() || !sink->call) {
                    return;
                }
                try {
                    sink->call(line);
                } catch (...) { // a throw turns the sink off for this run
                    sink->call = nullptr;
                }
            }
        });
}

} // namespace afterglow::juce_adapter::detail
