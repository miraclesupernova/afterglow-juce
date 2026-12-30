// LicenseController: the message thread's side of the licence, over a worker (LicenseWorker.cpp).
// Included by afterglow_juce.cpp.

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
    const ApiConfig& build = l.config();
    const Expect want{l.licenseId(),   build.productId,
                      build.accountId, std::string(keyMode(build.publishableKey)),
                      deviceId,        {}};
    const auto proof = verifyFor(l.token(), build.keys, l.serverNow(), want);
    // A denial may leave a trial running to its own end: verified here too, from both tokens.
    const bool trialGoesOn =
        s.state == LicenseState::Trial &&
        heldTrialEnd(l.token(), l.trialToken(), build.keys, l.serverNow(), want) != 0;
    if ((!proof || !proof->valid) && !trialGoesOn) {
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
    : link_(std::make_shared<detail::MessageLink<LicenseController>>(*this)),
      worker_(std::make_shared<detail::LicenseWorker>(std::move(factory), link_)) {}

LicenseController::~LicenseController() {
    link_->close(); // first: no message of the worker's finds this object from here on
    worker_->close();
    if (!thread_.close(kCloseMs)) {
        worker_->letGo();
    }
}

void LicenseController::start() {
    if (!started_.exchange(true)) {
        // The thread has a share of the worker, never of this object.
        if (!thread_.start([worker = worker_] { worker->run(); })) {
            started_ = false; // no thread to be had now: the next prepareToPlay or command tries
        }
    }
}

Snapshot LicenseController::published() const noexcept {
    return worker_->published();
}

std::uint32_t LicenseController::noticeSerial() const noexcept {
    return worker_->notices();
}

bool LicenseController::ticking() const noexcept {
    return worker_->ticking();
}

OpenedContent LicenseController::openContent(const void* data, std::size_t size) const {
    return worker_->openContent(data, size, started_.load());
}

void LicenseController::changed() {
    if (!changePosted_) {
        changePosted_ = detail::MessageLink<LicenseController>::post(link_, [](auto& c) {
            c.changePosted_ = false;
            c.sendSynchronousChangeMessage(); // last: a listener may destroy the controller
        });
    }
}

void LicenseController::show(View view, std::uint64_t commandsRun) {
    view_ = std::move(view);
    view_.download = worker_->download(); // its own thread may be further on
    // A command asked for since is still to come; a migration is running.
    view_.busy = view_.migrating || commandsRun < enqueued_;
    changed();
}

void LicenseController::showDownload() {
    view_.download = worker_->download();
    changed();
}

void LicenseController::stopped(std::string_view code) {
    stopped_ = code;
    if (view_.snapshot.state == LicenseState::Loading) {
        view_.snapshot.state = LicenseState::Unlicensed;
    }
    view_.busy = view_.migrating = false;
    view_.last = Outcome{};
    view_.last.kind = Outcome::Kind::Failed;
    view_.last.code = std::string(code);
    changed();
}

void LicenseController::enqueue(Action action, Command command) {
    JUCE_ASSERT_MESSAGE_THREAD
    if (!stopped_.empty()) {
        view_.lastAction = action;
        stopped(stopped_);
        return;
    }
    ++enqueued_;
    view_.busy = true;
    worker_->enqueue(action, std::move(command));
    changed();
    start();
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

void LicenseController::setBetaUpdates(bool on) {
    // The queue is the worker's own, so the worker is there whenever a command runs.
    enqueue(Action::BetaUpdates,
            [w = worker_.get(), on](Licensing&, std::int64_t) { return w->setBetaUpdates(on); });
}

void LicenseController::downloadUpdate() {
    JUCE_ASSERT_MESSAGE_THREAD
    const auto& u = view_.update;
    if (!u || u->kind != UpdateCheck::Kind::Available || !u->update || !u->update->installer) {
        return;
    }
    enqueue(Action::Download,
            [w = worker_.get(), version = u->update->version, id = u->update->installer->id](
                Licensing& l, std::int64_t) { return w->fetchUpdate(l, version, id); });
}

void LicenseController::cancelDownload() {
    worker_->cancelDownload();
}

void LicenseController::skipUpdate() {
    JUCE_ASSERT_MESSAGE_THREAD
    const auto& u = view_.update;
    if (!u) {
        return;
    }
    // The version on screen: the update, or the upgrade the licence doesn't cover.
    const auto& offer = u->kind == UpdateCheck::Kind::Available ? u->update : u->newest;
    if (offer) {
        enqueue(Action::SkipUpdate,
                [w = worker_.get(), version = offer->version](Licensing&, std::int64_t) {
                    return w->skipVersion(version);
                });
    }
}

juce::String LicenseController::diagnostics() const {
    JUCE_ASSERT_MESSAGE_THREAD
    return diagnosticsReport(view_, juce::Time::currentTimeMillis() / 1000);
}

} // namespace afterglow::juce_adapter
