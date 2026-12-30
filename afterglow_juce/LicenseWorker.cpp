// LicenseWorker: Licensing on the controller's thread, from the licence file's first read to the
// seat given back. vouchedFor() is in LicenseController.cpp. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter::detail {

LicenseWorker::LicenseWorker(LicenseController::BackendFactory factory,
                             std::shared_ptr<Link> controller)
    : controller_(std::move(controller)), factory_(std::move(factory)),
      download_(std::make_unique<UpdateDownload>([this] { downloadChanged(); })) {}

void LicenseWorker::close() {
    {
        // One step: finish() takes this lock before it lets requests through again, so the cancel
        // can't fall after that and end the seat's release.
        const std::lock_guard<std::mutex> lock(ownedMutex_);
        closing_.store(true, std::memory_order_release);
        if (backend_) {
            backend_->cancel(); // the request in flight ends now; finish() then gives a seat back
        }
        if (download_) {
            download_->cancel();
        }
    }
    wake_.signal();
}

void LicenseWorker::enqueue(Action action, Command command) {
    {
        const std::lock_guard<std::mutex> lock(queueMutex_);
        queue_.push_back(Queued{action, std::move(command)});
    }
    wake_.signal();
}

Snapshot LicenseWorker::published() const noexcept {
    Snapshot out;
    out.state = published_.load(std::memory_order_acquire);
    out.leaseLostAtMs = publishedLostAt_.load(std::memory_order_acquire);
    return out;
}

void LicenseWorker::keepOutcome(const Licensing& l, LicenseState state,
                                const Outcome* commandOutcome, Action action, std::int64_t now) {
    if (commandOutcome != nullptr && action != Action::Download) {
        lastOutcome_ = *commandOutcome;
        lastAction_ = action;
        lastAt_ = now;
        lastState_ = state;
        lastFor_ = l.licenseId();
        if (action == Action::Borrow && commandOutcome->code == "BORROWING_NOT_ALLOWED") {
            borrowingOffFor_ = l.licenseId();
        }
        // The server has no trial for this product (Messages.cpp words it): stop offering one.
        if (action == Action::Trial && commandOutcome->code == "NOT_FOUND") {
            trialOffered_ = false;
        }
        return;
    }
    // The start's failure is over once Licensing has read what it couldn't. A command's answer is
    // over once the licence has changed since: "No such serial" isn't said under a licence another
    // format brought, nor "Your licence is active" under one revoked today.
    const bool over =
        lastAction_ == Action::Nothing
            ? (lastOutcome_.code == outcome::kNoDeviceId && !device_.deviceId.empty()) ||
                  (lastOutcome_.code == outcome::kUnreadable && !l.licenseId().empty())
            : lastState_ != state || lastFor_ != l.licenseId();
    if (over) {
        lastOutcome_ = Outcome{};
        lastAction_ = Action::Nothing;
        lastAt_ = 0;
    }
}

void LicenseWorker::publish(Licensing& l, const Outcome* commandOutcome, Action action) {
    device_ = l.describeDevice(); // read again until it answers: the first read may fail
    const Snapshot s = vouchedFor(l, device_.deviceId);
    const std::int64_t now = backend_->clock().nowUnixSeconds();
    keepContentKeys(l); // before the state: whoever sees Licensed can open content
    publishedLostAt_.store(s.leaseLostAtMs, std::memory_order_release);
    published_.store(s.state, std::memory_order_release);
    keepOutcome(l, s.state, commandOutcome, action, now);
    View v;
    v.snapshot = s;
    v.claims = l.claims();
    const std::int64_t ends = v.claims ? settleEntitlements(*v.claims, l.serverNow()) : kNever;
    const std::int64_t entitlementEnds = ends == kNever ? kNever : now + (ends - l.serverNow());
    v.licenseId = l.licenseId();
    v.signIn = l.accountSignIn();
    if (!v.signIn) {
        signInFrom_ = v.licenseId;
    }
    v.last = lastOutcome_;
    v.lastAction = lastAction_;
    v.lastAtUnix = lastAt_;
    v.seatGivenBack = l.seatGivenBack();
    v.clockBehind = l.clockBehind();
    v.serviceProblem = l.serviceProblem();
    v.borrowHeldUntil = l.borrowHeldUntil();
    v.borrowingOff = !borrowingOffFor_.empty() && borrowingOffFor_ == l.licenseId();
    v.update = update_;
    v.betaUpdates = betaUpdates_;
    v.skippedVersion = skippedVersion_;
    v.trialOffered = trialOffered_;
    v.buyUrl = buyUrl_;
    v.testMode = keyMode(l.config().publishableKey) == "test";
    v.migrating = migrating_;
    v.notices = notices_.load(std::memory_order_acquire);
    v.nowUnix = now;
    v.diagnostics = diagnose(l);
    emitDiagnostics(v);
    viewAt_ = now;
    viewDueAt_ = std::min({nextScreenChange(v, now), now + kVouchSeconds, entitlementEnds});
    Link::post(controller_, [posted = std::move(v), done = completed_](
                                LicenseController& c) mutable { c.show(std::move(posted), done); });
}

void LicenseWorker::republishWhenDue(Licensing& l) {
    const std::int64_t now = backend_->clock().nowUnixSeconds();
    if (now >= viewDueAt_ || now < viewAt_) {
        publish(l, nullptr);
    }
}

void LicenseWorker::migrateIfDue(Licensing& l, const Outcome& loaded) {
    settleWhenLicensed(l);
    // A failed load (a bad build, an unreadable file) says nothing about what is held here.
    if (migrationSettled_ || loaded.kind == Outcome::Kind::Failed || closing()) {
        return;
    }
    const LegacyLicense found = backend_->legacyLicense();
    if (found.kind() == LegacyLicense::Kind::Nothing || closing()) {
        return; // nothing found: asked again next start, as an earlier version may come later
    }
    migrating_ = true;
    publish(l, nullptr);
    const std::int64_t ms = LicenseController::nowMs();
    const Outcome out = found.kind() == LegacyLicense::Kind::Key ? l.activate(found.data(), ms)
                                                                 : l.migrate(found.data(), ms);
    migrating_ = false;
    note(out);
    // A yes or a no settles it; no answer (offline, a timeout) leaves it for the next start.
    if (out.kind == Outcome::Kind::Ok || out.kind == Outcome::Kind::Denied ||
        out.kind == Outcome::Kind::Refused || out.code == outcome::kLegacySize) {
        backend_->settleMigration();
        migrationSettled_ = true;
    }
    publish(l, &out, Action::Migrate);
}

void LicenseWorker::settleWhenLicensed(const Licensing& l) {
    if (!migrationSettled_ && !l.licenseId().empty()) {
        backend_->settleMigration();
        migrationSettled_ = true;
    }
}

void LicenseWorker::endSignInWhenLicensed(Licensing& l) {
    if (l.accountSignIn() && l.licenseId() != signInFrom_ && allowsNewSession(l.snapshot()) &&
        l.snapshot().state != LicenseState::Trial) {
        l.cancelAccountSignIn(); // nobody needs its code any more: the screen shows the licence
        publish(l, nullptr);
    }
}

void LicenseWorker::run() {
    JUCE_AUTORELEASEPOOL {
        juce::Thread::setCurrentThreadName("Afterglow licensing");
        try {
            work();
        } catch (...) { // pluginConfig(), a hook, or no memory: licensing ends, the host doesn't
            stopped();
        }
        // Destroyed here, inside the limit the closing thread waits, whatever they wait for.
        std::unique_ptr<UpdateDownload> download;
        std::unique_ptr<Backend> backend;
        {
            const std::lock_guard<std::mutex> lock(ownedMutex_);
            download = std::move(download_);
            backend = std::move(backend_);
        }
    }
}

void LicenseWorker::stopped() noexcept {
    // Nothing was decided: no licence is known, and the screens must not wait for one.
    LicenseState loading = LicenseState::Loading;
    published_.compare_exchange_strong(loading, LicenseState::Unlicensed);
    ticking_.store(false, std::memory_order_release);
    try {
        // Before there was a backend, only the build's own configuration can have failed.
        Link::post(controller_, [code = backend_ ? outcome::kStopped : outcome::kBadConfig](
                                    LicenseController& c) { c.stopped(code); });
    } catch (...) { // no memory for the message either
    }
}

void LicenseWorker::work() {
    {
        auto made = factory_();
        const std::lock_guard<std::mutex> lock(ownedMutex_);
        backend_ = std::move(made);
    }
    if (closing() || !backend_) {
        return; // closed before it started, or a test's factory made none: nothing loaded
    }
    Licensing& l = backend_->licensing();
    open(l);
    while (!closing()) {
        runQueued(l);
        if (closing()) {
            break; // the host waits: nothing more is checked, only what closing needs
        }
        tick(l);
        // In seconds first: both are kNever when nothing is planned.
        const std::int64_t untilDue = std::clamp<std::int64_t>(
            std::min(l.nextTickUnix(), viewDueAt_) - backend_->clock().nowUnixSeconds(), 1,
            LicenseController::kTickMs / 1000);
        wake_.wait(static_cast<int>(untilDue * 1000));
    }
    finish(l);
}

void LicenseWorker::open(Licensing& l) {
    betaUpdates_ = backend_->betaUpdates();
    skippedVersion_ = backend_->skippedVersion();
    download_->attach(backend_->installerFetch(), backend_->downloadsFolder());
    trialOffered_ = backend_->offersTrial();
    buyUrl_ = backend_->buyUrl();
    migrationSettled_ = backend_->migrationSettled();
    if (auto given = backend_->diagnosticSink()) {
        sink_ = std::make_shared<Sink>(Sink{std::move(given)});
    }
    const Outcome loaded = l.load(LicenseController::nowMs());
    note(loaded);
    // A load that failed says why on the screen (BAD_CONFIG, NO_DEVICE_ID, an unreadable
    // file) before anyone acts: the headline alone reads "not activated".
    publish(l, loaded.kind == Outcome::Kind::Failed ? &loaded : nullptr);
    migrateIfDue(l, loaded);
}

void LicenseWorker::runQueued(Licensing& l) {
    while (!closing()) {
        Queued command;
        {
            const std::lock_guard<std::mutex> lock(queueMutex_);
            if (queue_.empty()) {
                return;
            }
            command = std::move(queue_.front());
            queue_.pop_front();
        }
        const Outcome out = command.run(l, LicenseController::nowMs());
        ++completed_;
        note(out);
        publish(l, &out, command.action);
    }
}

void LicenseWorker::tick(Licensing& l) {
    ticking_.store(true, std::memory_order_release);
    l.wantContentKey(keyWanted_.load(std::memory_order_acquire));
    const Outcome ticked = l.tick(LicenseController::nowMs());
    note(ticked);
    if (ticked.accountSignIn) {
        publish(l, &ticked, Action::SignIn); // approved, denied or expired in the browser
    } else if (ticked.transition.changed || ticked.kind != Outcome::Kind::Idle) {
        publish(l, nullptr);
    }
    ticking_.store(false, std::memory_order_release); // after its answer is published
    endSignInWhenLicensed(l);
    settleWhenLicensed(l);
    checkUpdatesWhenDue(l);
    if (backend_->callsMade() != callsShown_) {
        publish(l, nullptr); // a call no View showed yet, such as an unanswered update check
    }
    republishWhenDue(l);
}

void LicenseWorker::finish(Licensing& l) {
    if (letGo_.load(std::memory_order_acquire)) {
        return; // too late: another controller may have this computer's seat, and the file
    }
    // Give a floating seat back to the others, briefly: the host is closing the plugin. Not a
    // borrowed one: a borrow is held offline across quitting until it ends. Not release(),
    // which records the seat as given back, so the next launch would wait for a click.
    const bool leased = l.snapshot().state == LicenseState::FloatingLeased && !l.borrowed();
    if (leased) {
        const std::lock_guard<std::mutex> lock(ownedMutex_); // after close()'s cancel
        backend_->resume(LicenseController::kShutdownReleaseMs);
    }
    if (leased || l.unsaved()) { // a new seat the file never got is written now or lost
        l.releaseOnClose(LicenseController::nowMs());
    }
}

} // namespace afterglow::juce_adapter::detail
