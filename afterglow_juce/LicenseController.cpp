// LicenseController: Licensing on one worker thread. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {

namespace {

/// How long a published state stands before its token is verified again.
constexpr std::int64_t kVouchSeconds = 60 * 60;

/// The state to publish: Licensing's, unless it lets a plugin play and the token in hand
/// doesn't say so. The token is verified here from the start, whatever Licensing made of it and
/// apart from its own recheck, so neither place is the only one that decides. An Expired
/// published here silences new instances only: one that plays keeps its audio, as ever.
Snapshot vouchedFor(const Licensing& l, const std::string& deviceId) {
    Snapshot s = l.snapshot();
    if (!allowsNewSession(s)) {
        return s;
    }
    if (s.state == LicenseState::Trial && l.claims() && !l.claims()->valid) {
        return s; // a denial that leaves a trial running until its next launch
    }
    const ApiConfig& build = l.config();
    const Expect want{l.licenseId(),   build.productId,
                      build.accountId, std::string(keyMode(build.publishableKey)),
                      deviceId,        {}};
    const auto proof = verifyFor(l.token(), build.keys, l.serverNow(), want);
    if (!proof || !proof->valid) {
        s.state = LicenseState::Expired;
    }
    return s;
}

} // namespace

// A shipped build: this machine, as pluginConfig() describes the seller.
LicenseController::BackendFactory LicenseController::defaultFactory() {
    return [] {
        PluginConfig config = pluginConfig();
        MachinePorts machine = thisMachine(config);
        return makeBackend(std::move(config), std::move(machine));
    };
}

LicenseController::LicenseController() : LicenseController(defaultFactory()) {}

LicenseController::LicenseController(BackendFactory factory)
    : juce::Thread("Afterglow licensing"), factory_(std::move(factory)),
      download_(std::make_unique<UpdateDownload>([this] { downloadChanged(); })) {
    // Made here, on one thread: the download's thread copies it later, and never first.
    const juce::WeakReference<LicenseController> warm(this);
}

LicenseController::~LicenseController() {
    signalThreadShouldExit();
    {
        const std::lock_guard<std::mutex> lock(backendMutex_);
        if (backend_) {
            backend_->cancel(); // the request in flight ends now; run() then gives a seat back
        }
    }
    wake_.signal();
    // The worker's last request waits at most kShutdownReleaseMs to connect.
    stopThread(4 * kShutdownReleaseMs);
    download_.reset(); // cancels and waits: no thread of this binary's outlives it
    masterReference.clear();
}

void LicenseController::start() {
    if (!started_.exchange(true)) {
        startThread(juce::Thread::Priority::low);
    }
}

void LicenseController::enqueue(Action action, Command command) {
    JUCE_ASSERT_MESSAGE_THREAD {
        const std::lock_guard<std::mutex> lock(queueMutex_);
        queue_.push_back(Queued{action, std::move(command)});
    }
    ++enqueued_;
    view_.busy = true;
    sendChangeMessage();
    start();
    wake_.signal();
}

void LicenseController::activate(const juce::String& serial) {
    enqueue(Action::Activate, [s = serial.toStdString()](Licensing& l, std::int64_t ms) {
        return l.activate(s, ms);
    });
}
void LicenseController::startTrial(const juce::String& email, TrialOptions options) {
    enqueue(Action::Trial, [e = email.toStdString(), options](Licensing& l, std::int64_t ms) {
        return l.startTrial(e, ms, options);
    });
}
void LicenseController::checkNow() {
    enqueue(Action::Check, [](Licensing& l, std::int64_t ms) { return l.check(ms); });
}
void LicenseController::lease() {
    enqueue(Action::Lease, [](Licensing& l, std::int64_t ms) { return l.lease(ms); });
}
void LicenseController::borrow(std::int64_t seconds) {
    enqueue(Action::Borrow,
            [seconds](Licensing& l, std::int64_t ms) { return l.borrow(seconds, ms); });
}
void LicenseController::release() {
    enqueue(Action::Release, [](Licensing& l, std::int64_t ms) { return l.release(ms); });
}
void LicenseController::deactivate() {
    enqueue(Action::Deactivate, [](Licensing& l, std::int64_t ms) { return l.deactivate(ms); });
}

void LicenseController::saveOfflineRequest(const juce::File& to) {
    enqueue(Action::OfflineRequest, [to](Licensing& l, std::int64_t ms) {
        auto r = l.offlineRequest(ms);
        if (r.outcome.kind == Outcome::Kind::Ok) {
            const bool written = to.replaceWithText(juce::String(r.text), false, false, "\n");
            r.outcome.kind = written ? Outcome::Kind::Ok : Outcome::Kind::Failed;
            r.outcome.code = written ? kRequestSaved : kRequestNotWritten;
        }
        return r.outcome;
    });
}

void LicenseController::importLicenseFile(const juce::File& from) {
    enqueue(Action::OfflineImport, [from](Licensing& l, std::int64_t ms) {
        // A licence file is a few KiB; anything over the limit is not one.
        if (!from.existsAsFile() ||
            from.getSize() > static_cast<juce::int64>(kMaxOfflineFileBytes)) {
            Outcome out;
            out.kind = Outcome::Kind::Failed;
            out.code = kFileNotRead;
            return out;
        }
        return l.importLicenseFile(from.loadFileAsString().toStdString(), ms);
    });
}

void LicenseController::signInWithAccount() {
    enqueue(Action::SignIn, [](Licensing& l, std::int64_t ms) { return l.beginAccountSignIn(ms); });
}

void LicenseController::cancelAccountSignIn() {
    enqueue(Action::CancelSignIn, [](Licensing& l, std::int64_t) {
        l.cancelAccountSignIn();
        return Outcome{};
    });
}

void LicenseController::publish(Licensing& l, const Outcome* commandOutcome, Action action) {
    device_ = l.describeDevice(); // read again until it answers: the first read may fail
    const bool startOver =
        (lastOutcome_.code == outcome::kNoDeviceId && !device_.deviceId.empty()) ||
        (lastOutcome_.code == outcome::kUnreadable && !l.licenseId().empty());
    if (lastAction_ == Action::None && startOver) {
        lastOutcome_ = Outcome{}; // the start's failure is over: Licensing has read the file
    }
    const Snapshot s = vouchedFor(l, device_.deviceId);
    const std::int64_t now = backend_->clock().nowUnixSeconds();
    keepContentKeys(l); // before the state: whoever sees Licensed can open content
    publishedLostAt_.store(s.leaseLostAtMs, std::memory_order_release);
    published_.store(s.state, std::memory_order_release);
    if (commandOutcome != nullptr && action != Action::Download) {
        lastOutcome_ = *commandOutcome;
        lastAction_ = action;
        lastAt_ = now;
        if (action == Action::Borrow && commandOutcome->code == "BORROWING_NOT_ALLOWED") {
            borrowingOffFor_ = l.licenseId();
        }
        // The server has no trial for this product (Messages.cpp words it): stop offering one.
        if (action == Action::Trial && commandOutcome->code == "NOT_FOUND") {
            trialOffered_ = false;
        }
    }
    View v;
    v.snapshot = s;
    v.claims = l.claims();
    const std::int64_t ends = v.claims ? settleEntitlements(*v.claims, l.serverNow()) : kNever;
    const std::int64_t entitlementEnds = ends == kNever ? kNever : now + (ends - l.serverNow());
    v.licenseId = l.licenseId();
    v.signIn = l.accountSignIn();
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
    v.download = download_->state();
    v.trialOffered = trialOffered_;
    v.buyUrl = buyUrl_;
    v.migrating = migrating_;
    v.notices = notices_.load(std::memory_order_acquire);
    v.nowUnix = now;
    v.diagnostics = diagnose(l);
    emitDiagnostics(v);
    viewAt_ = now;
    viewDueAt_ = std::min({nextScreenChange(v, now), now + kVouchSeconds, entitlementEnds});
    juce::MessageManager::callAsync([self = juce::WeakReference<LicenseController>(this),
                                     posted = std::move(v), done = completed_]() mutable {
        if (auto* c = self.get()) {
            c->view_ = std::move(posted);
            c->view_.download = c->download_->state(); // its own thread may be further on
            // A command asked for since is still to come; a migration is running.
            c->view_.busy = c->view_.migrating || done < c->enqueued_;
            c->sendChangeMessage();
        }
    });
}

void LicenseController::republishWhenDue(Licensing& l) {
    const std::int64_t now = backend_->clock().nowUnixSeconds();
    if (now >= viewDueAt_ || now < viewAt_) {
        publish(l, nullptr);
    }
}

void LicenseController::migrateIfDue(Licensing& l, const Outcome& loaded) {
    settleWhenLicensed(l);
    // A failed load (a bad build, an unreadable file) says nothing about what is held here.
    if (migrationSettled_ || loaded.kind == Outcome::Kind::Failed) {
        return;
    }
    const LegacyLicense found = backend_->legacyLicense();
    if (found.kind() == LegacyLicense::Kind::None || threadShouldExit()) {
        return; // nothing found: asked again next start, as an earlier version may come later
    }
    migrating_ = true;
    publish(l, nullptr);
    const Outcome out = found.kind() == LegacyLicense::Kind::Key ? l.activate(found.data(), nowMs())
                                                                 : l.migrate(found.data(), nowMs());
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

void LicenseController::settleWhenLicensed(const Licensing& l) {
    if (!migrationSettled_ && !l.licenseId().empty()) {
        backend_->settleMigration();
        migrationSettled_ = true;
    }
}

void LicenseController::run() {
    {
        auto made = factory_();
        const std::lock_guard<std::mutex> lock(backendMutex_);
        backend_ = std::move(made);
    }
    if (threadShouldExit()) {
        return; // closed before it started: nothing loaded, nothing to give back
    }
    Licensing& l = backend_->licensing();
    betaUpdates_ = backend_->betaUpdates();
    skippedVersion_ = backend_->skippedVersion();
    download_->attach(backend_->installerFetch(), backend_->downloadsFolder());
    trialOffered_ = backend_->offersTrial();
    buyUrl_ = backend_->buyUrl();
    migrationSettled_ = backend_->migrationSettled();
    if (auto given = backend_->diagnosticSink()) {
        hasSink_ = true;
        juce::MessageManager::callAsync([self = juce::WeakReference<LicenseController>(this),
                                         sink = std::move(given)]() mutable {
            if (auto* c = self.get()) {
                c->sink_ = std::move(sink);
            }
        });
    }
    Outcome loaded = l.load(nowMs());
    note(loaded);
    // A load that failed says why on the screen (BAD_CONFIG, NO_DEVICE_ID, an unreadable
    // file) before anyone acts: the headline alone reads "not activated".
    publish(l, loaded.kind == Outcome::Kind::Failed ? &loaded : nullptr);
    migrateIfDue(l, loaded);
    while (!threadShouldExit()) {
        for (;;) {
            Queued command;
            {
                const std::lock_guard<std::mutex> lock(queueMutex_);
                if (queue_.empty()) {
                    break;
                }
                command = std::move(queue_.front());
                queue_.pop_front();
            }
            const Outcome out = command.run(l, nowMs());
            ++completed_;
            note(out);
            publish(l, &out, command.action);
            if (threadShouldExit()) {
                break;
            }
        }
        if (threadShouldExit()) {
            break; // the host waits: nothing more is checked, only what closing needs
        }
        ticking_.store(true, std::memory_order_release);
        l.wantContentKey(keyWanted_.load(std::memory_order_acquire));
        const Outcome ticked = l.tick(nowMs());
        note(ticked);
        if (ticked.accountSignIn) {
            publish(l, &ticked, Action::SignIn); // approved, denied or expired in the browser
        } else if (ticked.transition.changed || ticked.kind != Outcome::Kind::Idle) {
            publish(l, nullptr);
        }
        ticking_.store(false, std::memory_order_release); // after its answer is published
        settleWhenLicensed(l);
        checkUpdatesWhenDue(l);
        if (backend_->callsMade() != callsShown_) {
            publish(l, nullptr); // a call no View showed yet, such as an unanswered update check
        }
        republishWhenDue(l);
        // In seconds first: both are kNever when nothing is planned.
        const std::int64_t untilDue = std::clamp<std::int64_t>(
            std::min(l.nextTickUnix(), viewDueAt_) - backend_->clock().nowUnixSeconds(), 1,
            kTickMs / 1000);
        const int wait = static_cast<int>(untilDue * 1000);
        wake_.wait(wait);
    }
    // Give a floating seat back to the others, briefly: the host is closing the plugin. Not a
    // borrowed one: a borrow is held offline across quitting until it ends. Not release(),
    // which records the seat as given back, so the next launch would wait for a click.
    const bool leased = l.snapshot().state == LicenseState::FloatingLeased && !l.borrowed();
    if (leased) {
        backend_->resume(kShutdownReleaseMs);
    }
    if (leased || l.unsaved()) { // a new seat the file never got is written now or lost
        l.releaseOnClose(nowMs());
    }
}

} // namespace afterglow::juce_adapter
