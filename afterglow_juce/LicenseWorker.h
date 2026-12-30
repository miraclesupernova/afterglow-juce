/// @file LicenseWorker.h
/// The licence worker: what runs on the LicenseController's thread, and everything that thread
/// touches. Internal.
///
/// The controller and the thread share it, so whichever lets go last destroys it: the controller
/// at an ordinary close, the thread when the controller could wait for it no longer (code of the
/// seller's that takes its time). It reaches the controller only over a MessageLink, which the
/// controller's destructor closes: a worker let go has nobody left to tell.
#pragma once

namespace afterglow::juce_adapter::detail {

/// One controller's worker.
class LicenseWorker {
  public:
    using Link = MessageLink<LicenseController>;
    using Command = std::function<Outcome(Licensing&, std::int64_t nowMs)>;

    LicenseWorker(LicenseController::BackendFactory factory, std::shared_ptr<Link> controller);
    LicenseWorker(const LicenseWorker&) = delete;
    LicenseWorker& operator=(const LicenseWorker&) = delete;

    /// The thread's body: to the end, whatever the factory or a hook throws.
    void run();
    /// The host is closing the plugin: ends the request and the download in flight, and has run()
    /// do only what closing needs. Any thread.
    void close();
    /// Nobody waits for run() any more, and another controller may already use the licence file: it
    /// leaves the file and the seat alone from now on. Any thread.
    void letGo() { letGo_.store(true, std::memory_order_release); }

    /// Queues a command. Any thread.
    void enqueue(Action action, Command command);
    /// Has the loop look round now. Any thread.
    void wake() const { wake_.signal(); }

    Snapshot published() const noexcept;
    std::uint32_t notices() const noexcept { return notices_.load(std::memory_order_acquire); }
    bool ticking() const noexcept { return ticking_.load(std::memory_order_acquire); }
    /// As LicenseController::openContent(). wait: the thread was started, so the file is read soon.
    OpenedContent openContent(const void* data, std::size_t size, bool wait) const;
    /// The update's download now; none once run() has ended.
    DownloadView download() const;
    void cancelDownload();

    // Commands with state of the worker's own (LicenseWorkerUpdates.cpp).
    Outcome setBetaUpdates(bool on);
    Outcome skipVersion(const std::string& version);
    Outcome fetchUpdate(Licensing& licensing, const std::string& version, const std::string& id);

  private:
    struct Queued {
        Action action = Action::Nothing;
        Command run;
    };
    /// The seller's onDiagnostic, for the message thread, which alone calls it. Shared with the
    /// messages that carry its lines, so nothing of the controller's is held while it runs.
    struct Sink {
        std::function<void(const juce::String&)> call; ///< Empty once it threw.
    };

    bool closing() const noexcept { return closing_.load(std::memory_order_acquire); }
    void work();
    /// Says that work() threw: nothing answers a command from here on.
    void stopped() noexcept;
    /// Reads what the build and this computer set, and the licence file, and publishes it.
    void open(Licensing& licensing);
    void runQueued(Licensing& licensing);
    void tick(Licensing& licensing);
    /// Gives a floating seat back and writes a seat the file never got.
    void finish(Licensing& licensing);
    void publish(Licensing& licensing, const Outcome* commandOutcome,
                 Action action = Action::Nothing);
    /// What the last command answered: forgotten once the licence has moved on without it.
    void keepOutcome(const Licensing& licensing, LicenseState state, const Outcome* commandOutcome,
                     Action action, std::int64_t now);
    /// Ends a sign-in with an account when a licence came another way (another format's).
    void endSignInWhenLicensed(Licensing& licensing);
    /// Adds the keys the licence brings to those openContent() uses.
    void keepContentKeys(const Licensing& licensing);
    /// Publishes again when the screens' words have changed with time alone since the last
    /// View (or the clock went back), so View::nowUnix is never stale for them.
    void republishWhenDue(Licensing& licensing);
    /// Posts the download's state to the View (any thread).
    void downloadChanged();
    /// Checks for updates when one is due, and publishes the answer.
    void checkUpdatesWhenDue(Licensing& licensing);
    /// At the start, sends what an earlier version left here, unless migration is settled.
    /// loaded: the load's outcome (nothing is sent after a failed load).
    void migrateIfDue(Licensing& licensing, const Outcome& loaded);
    /// Settles migration once this computer holds an Afterglow licence or trial.
    void settleWhenLicensed(const Licensing& licensing);
    /// Counts a notice, and keeps a storage failure for diagnostics.
    void note(const Outcome& out);
    /// The View's diagnostics.
    Diagnostics diagnose(const Licensing& licensing);
    /// Gives the diagnostic sink this View's new lines, on the message thread.
    void emitDiagnostics(const View& view);

    const std::shared_ptr<Link> controller_;
    LicenseController::BackendFactory factory_;

    // From any thread.
    mutable std::mutex ownedMutex_; // for the two pointers: run() makes and destroys what they own
    std::unique_ptr<Backend> backend_;         // used by the worker alone, but for cancel()
    std::unique_ptr<UpdateDownload> download_; // its own locks
    std::atomic<bool> closing_{false};
    std::atomic<bool> letGo_{false};
    std::atomic<LicenseState> published_{LicenseState::Loading};
    std::atomic<std::int64_t> publishedLostAt_{0};
    std::atomic<bool> ticking_{false};
    std::atomic<std::uint32_t> notices_{0};
    std::mutex queueMutex_;
    std::deque<Queued> queue_; // guarded by queueMutex_
    mutable std::mutex contentMutex_;
    mutable std::condition_variable contentReady_;
    mutable std::atomic<bool> keyWanted_{false}; // content waits for a key no answer brought yet
    std::vector<ContentKey> contentKeys_;        // guarded by contentMutex_; only ever added to
    bool contentRead_ = false; // guarded by contentMutex_: the licence file was read
    juce::WaitableEvent wake_;

    // The worker's alone.
    std::uint64_t completed_ = 0; // commands run
    Outcome lastOutcome_;
    Action lastAction_ = Action::Nothing;
    std::int64_t lastAt_ = 0;
    LicenseState lastState_ = LicenseState::Loading; // the state lastOutcome_ was said about
    std::string lastFor_;                            // and the licence
    std::string signInFrom_;                         // the licence held as a sign-in begins
    std::int64_t viewAt_ = 0;                        // the last View's nowUnix
    std::int64_t viewDueAt_ = kNever;                // when the last View is due again
    std::optional<UpdateCheck> update_;
    std::int64_t nextUpdateCheck_ = 0; // Unix seconds
    std::string updateFor_;            // the licence update_ was checked for
    std::string borrowingOffFor_;      // the licence a borrow was refused for
    bool betaUpdates_ = false;         // the customer's opt-in
    std::string buyUrl_;               // PluginConfig::buyUrl
    std::string skippedVersion_;       // Backend::skippedVersion()
    bool trialOffered_ = true;         // the build has a trial, and the server agrees
    bool migrationSettled_ = true;     // Backend::migrationSettled(), as of the start
    bool migrating_ = false;           // migrateIfDue() is sending
    DeviceIdentity device_;            // describeDevice(), of the last View
    std::string storageFailure_;       // the last storage failure's code
    std::int64_t storageFailureAt_ = 0;
    std::uint64_t callsShown_ = 0;            // the calls the last View carried
    std::uint64_t callsLogged_ = 0;           // the calls given to the sink
    std::optional<LicenseState> stateLogged_; // the state given to the sink
    std::shared_ptr<Sink> sink_;              // none when the build has no onDiagnostic
};

} // namespace afterglow::juce_adapter::detail
