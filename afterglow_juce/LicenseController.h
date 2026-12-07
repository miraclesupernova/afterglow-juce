/// @file LicenseController.h
/// Headless licence controller: one per plugin binary in a process (each format is its own
/// binary with hidden symbols, so formats share the licence *file*, not this object). Every
/// instance of the plugin reaches it through juce::SharedResourcePointer.
///
/// It owns afterglow-core's Licensing (licensing.hpp) on one worker thread, the
/// only thread that touches it:
/// - start() (from PluginSession::prepare, never a constructor: scan safety) starts the
///   worker, which loads the licence file and ticks: at once, then when nextTickUnix() passes
///   and at least every kTickMs, so another format's activation is seen. It also wakes when
///   the screens' words change with time alone (a borrow's end, a trial's day), and publishes.
/// - The UI's commands (activate, trial, deactivate, ...) are queued from the message thread
///   and run on the worker in order; busy() is true until the last one has run.
/// - After each step the worker publishes the snapshot to two lock-free atomics, which
///   PluginSession reads on the audio thread, and posts a View to the message thread
///   (callAsync, guarded by a WeakReference), then broadcasts a change.
/// - The destructor (the last instance closing) cancels the request in flight, gives a
///   floating seat back within kShutdownReleaseMs (an ordinary lease, never a borrowed seat,
///   which is held offline until its borrow ends), and joins the worker before the binary can
///   be unloaded (a thread outliving its plugin crashes the host).
#pragma once

#include <afterglow/coverage.hpp>
#include <afterglow/licensing.hpp>
#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string_view>

namespace afterglow::juce_adapter {

class JuceTransport;

/// The ports a controller runs on. The production one is built from pluginConfig(); tests
/// pass their own.
struct Backend {
    virtual ~Backend() = default;
    virtual Licensing& licensing() = 0;
    /// The wall clock Licensing runs on, so the worker sleeps until its nextTickUnix().
    virtual const Clock& clock() const = 0;
    /// Aborts the request in flight and refuses new ones (shutdown). Any thread.
    virtual void cancel() {}
    /// Accepts requests again, with this connection timeout (the shutdown release).
    virtual void resume(int timeoutMs) { (void)timeoutMs; }
    /// Whether the customer opted in to beta updates on this computer, kept beside the licence
    /// file so every format of the plugin shares it. Worker thread.
    virtual bool betaUpdates() const { return false; }
    /// Remembers the opt-in. Returns false if it could not be saved. Worker thread.
    virtual bool setBetaUpdates(bool on) { return !on; }
    /// PluginConfig::offersTrial: the product has a trial to offer.
    virtual bool offersTrial() const { return true; }
    /// PluginConfig::buyUrl, as the build gave it.
    virtual std::string buyUrl() const { return {}; }
    /// What an earlier version left on this computer (PluginConfig::findLicenseToMigrate),
    /// or none. Worker thread.
    virtual LegacyLicense legacyLicense() { return LegacyLicense::none(); }
    /// Whether migration is settled on this computer: it had a definite answer, or
    /// an Afterglow licence was held here. Kept beside the licence file, so every format
    /// shares it and a deactivation doesn't bring the old licence back. Worker thread.
    virtual bool migrationSettled() const { return true; }
    /// Records that migration is settled. Worker thread.
    virtual void settleMigration() {}
    /// The build, the licence folder and the recent calls, for diagnostics. May read
    /// the folder; writes nothing. Worker thread.
    virtual DiagnosticsFacts diagnosticsFacts() const { return {}; }
    /// How many server calls this run made: a new one means the diagnostics are out of date.
    virtual std::uint64_t callsMade() const { return 0; }
    /// PluginConfig::onDiagnostic, or empty.
    virtual std::function<void(const juce::String&)> diagnosticSink() const { return {}; }
};

/// What diagnostics show, gathered by the worker for each View.
struct Diagnostics {
    DiagnosticsFacts facts;
    DeviceIdentity device;         ///< Licensing::describeDevice(), at the start.
    ApiConfig config;              ///< The seller's IDs, the key's mode and the trusted key IDs.
    bool migrationSettled = false; ///< Backend::migrationSettled().
    bool unsaved = false;          ///< Licensing::unsaved().
    std::string storageFailure;    ///< The last FILE_UNREADABLE or FILE_NOT_SAVED; empty if none.
    std::int64_t storageFailureAtUnix = 0;
    int utcOffsetSeconds = 0; ///< This computer's time zone when the View was made.
};

/// The machine a backend runs on: its licence folder, its ID and its clock.
struct MachinePorts {
    std::optional<std::string> folder;        ///< None: no licence file can be kept here.
    std::unique_ptr<Fingerprint> fingerprint; ///< The machine ID.
    std::unique_ptr<Clock> clock;             ///< The wall clock.
};

/// This machine for a seller: the licence folder for the account's product (paths.hpp), the
/// platform's machine ID and the system clock. No IO until the backend uses them.
MachinePorts thisMachine(const PluginConfig& config);

/// The backend on real IO: JuceTransport to config.apiBase, the licence file and its lock in
/// machine.folder, the machine's fingerprint and clock. Call it on the worker (the factory).
std::unique_ptr<Backend> makeBackend(PluginConfig config, MachinePorts machine);

/// What the UI shows: a copy made on the worker, read on the message thread.
/// What the customer last asked for, so the screen can say how it went ("Checked at 14:32").
enum class Action {
    None,
    Activate,
    Trial,
    Check,
    Lease,
    Borrow,
    Release,
    Deactivate,
    OfflineRequest,
    OfflineImport,
    SignIn,
    CancelSignIn,
    BetaUpdates,
    Migrate, ///< The start's migration of an earlier version's licence.
};

struct View {
    Snapshot snapshot;
    std::optional<Claims> claims; ///< The verified token in hand.
    std::string licenseId;
    Outcome last;                     ///< The last command's outcome (Idle before the first).
    Action lastAction = Action::None; ///< The command that answered last.
    std::int64_t lastAtUnix = 0;      ///< When it answered, Unix seconds.
    bool seatGivenBack = false;       ///< Licensing::seatGivenBack().
    bool clockBehind = false;         ///< Licensing::clockBehind(): Expired by the clock guard.
    /// Licensing::borrowHeldUntil(): this computer's borrow counts on the server until then,
    /// given back early or not, and only the seller can remove the computer sooner.
    std::int64_t borrowHeldUntil = 0;
    /// When the worker made this View, on the backend's clock (the one Licensing decides by),
    /// Unix seconds: the screens date everything by it, never by the wall clock, so what they
    /// show agrees with the licence logic. The worker publishes again whenever the screens'
    /// words would change with time alone (nextScreenChange), so it is never stale for them.
    std::int64_t nowUnix = 0;
    /// The server refused to lend this licence's seat (BORROWING_NOT_ALLOWED: its policy has
    /// no borrowing). No answer says so before a borrow is asked for, so until one is refused
    /// the screen offers it.
    bool borrowingOff = false;
    /// The last update check's answer, once one was made: made in the background
    /// while a licence is in use, then daily.
    std::optional<UpdateCheck> update;
    /// The customer opted in to beta updates: the update check asks the beta channel, which
    /// also offers newer stable releases.
    bool betaUpdates = false;
    /// Activation by account in progress: the code to show and the page to open.
    std::optional<AccountSignIn> signIn;
    /// The screen offers a trial: the build says the product has one (PluginConfig::offersTrial)
    /// and the server has not answered a trial with NOT_FOUND (none for this product) since
    /// the controller started.
    bool trialOffered = true;
    /// PluginConfig::buyUrl as given; buyLink() is what the screens may open.
    std::string buyUrl;
    /// The start is sending the licence an earlier version left here: busy too.
    bool migrating = false;
    bool busy = false;         ///< A command is queued or running.
    Diagnostics diagnostics;   ///< For diagnosticsReport() and "Copy diagnostics".
    std::uint32_t notices = 0; ///< As noticeSerial(), when the View was made.

    /// The licence is sold by subscription (the token's subscription claim): paid as it goes,
    /// or owned for good by rent-to-own. False without a token in hand, as before the first
    /// answer after a launch whose token had ended.
    bool isSubscription() const noexcept { return claims && claims->subscription; }
    /// The end of what the subscription paid for (Unix seconds): the licence works a grace past
    /// it. 0 when it is no subscription, or once it is owned.
    std::int64_t paidThroughUnix() const noexcept { return claims ? claims->paidThrough : 0; }
    /// With paidThroughUnix(): when the licence stops working unless the subscription renews,
    /// the end of the grace past what was paid (Unix seconds). 0 when not known.
    std::int64_t graceUntilUnix() const noexcept { return claims ? claims->graceUntil : 0; }
    /// The end a trial counts its days to, Unix seconds: Claims::trialUntil, or exp from a
    /// server that doesn't send it (exp alone stops at the offline grace, short of a longer
    /// trial's end). 0 without claims.
    std::int64_t trialEndUnix() const noexcept {
        if (!claims) {
            return 0;
        }
        return claims->trialUntil > 0 ? claims->trialUntil : claims->exp;
    }
    /// An Expired trial whose valid token ran out offline (it lasts the offline grace) before
    /// the trial itself: it needs a connection, not a purchase. Only with the server's
    /// trial_until: a denial, or a server without it, means the trial ended.
    bool trialAwaitsConnection(std::int64_t at) const noexcept {
        return snapshot.state == LicenseState::Expired && !clockBehind && claims && claims->trial &&
               claims->valid && claims->trialUntil > at;
    }
    /// Rent-to-own made the subscription's licence the buyer's for good: no more payments.
    bool ownedOutright() const noexcept { return claims && claims->owned; }
    /// buyUrl if it is an https link, else empty: the screens open nothing else.
    std::string buyLink() const;

    /// Whether the licence in use grants entitlement code (coverage.hpp): false without one, or
    /// when its state lets no new session play (expired, revoked, unlicensed). The plugin
    /// decides what a missing entitlement means, such as a feature hidden; the SDK never
    /// silences audio for it.
    bool hasEntitlement(std::string_view code) const noexcept {
        return claims && allowsNewSession(snapshot) && afterglow::hasEntitlement(*claims, code);
    }
    /// Whether the licence in hand covers this build (coverage.hpp): pass the plugin's version
    /// (JucePlugin_VersionString) and the release date compiled into it. True without a
    /// licence, which limits nothing; ask the state whether it may play. The plugin decides
    /// what an uncovered build means, such as an upgrade offer; the SDK never silences audio
    /// for it.
    bool coversBuild(std::string_view version, std::int64_t releaseDateUnix) const noexcept {
        return !claims || afterglow::coversBuild(*claims, version, releaseDateUnix);
    }
};

/// Owns the licence state for this binary and broadcasts changes to the UI.
class LicenseController : public juce::ChangeBroadcaster, private juce::Thread {
  public:
    static_assert(std::atomic<LicenseState>::is_always_lock_free,
                  "the audio thread reads the published state");

    /// How often the worker ticks at least.
    static constexpr int kTickMs = 60'000;
    /// How long shutdown waits to give a floating seat back.
    static constexpr int kShutdownReleaseMs = 2'000;

    /// Makes the ports, on the worker thread when it starts.
    using BackendFactory = std::function<std::unique_ptr<Backend>()>;

    /// The production controller, from pluginConfig() on thisMachine(). No IO and no
    /// pluginConfig() call until start(): even the home-folder lookup is a directory-service
    /// call on some Macs, and hosts construct plugins while scanning.
    LicenseController();
    /// A controller on the ports the factory makes (tests).
    explicit LicenseController(BackendFactory factory);
    ~LicenseController() override;

    LicenseController(const LicenseController&) = delete;
    LicenseController& operator=(const LicenseController&) = delete;

    /// Starts the worker once. Later calls do nothing. Any thread.
    void start();

    /// The caller's monotonic clock for Event::nowMs and SessionInput::nowMs: one clock for
    /// the controller and every session. Real-time safe.
    static std::int64_t nowMs() noexcept {
        return static_cast<std::int64_t>(juce::Time::getMillisecondCounterHiRes());
    }

    /// The current snapshot, from any thread (lock-free). The loss time is stored before the
    /// state, so a reader that sees FloatingLeaseLost also sees when it happened.
    Snapshot published() const noexcept {
        Snapshot out;
        out.state = published_.load(std::memory_order_acquire);
        out.leaseLostAtMs = publishedLostAt_.load(std::memory_order_acquire);
        return out;
    }

    /// Increments whenever a transition asks for a notice. The UI remembers the last value it
    /// showed, so a notice cannot be lost when ChangeBroadcaster coalesces messages.
    std::uint32_t noticeSerial() const noexcept { return notices_.load(std::memory_order_acquire); }

    /// True while the worker is in its own check (Licensing::tick), which may be waiting on
    /// the server: unlike a command, it doesn't make the View busy. From any thread. For the
    /// demo's test hooks, whose "settled" must not come before a check's answer: a refused
    /// connection takes Windows about two seconds.
    bool ticking() const noexcept { return ticking_.load(std::memory_order_acquire); }

    /// The diagnostics report (diagnosticsReport()) of the latest View, to paste into a
    /// message to support. Message thread only.
    juce::String diagnostics() const;

    /// The latest View. Message thread only.
    const View& view() const noexcept {
        JUCE_ASSERT_MESSAGE_THREAD
        return view_;
    }

    /// Commands for the UI: queued, run on the worker in order. Message thread.
    void activate(const juce::String& serial);
    void startTrial(const juce::String& email);
    void checkNow();
    void lease();
    void borrow(std::int64_t seconds);
    void release();
    void deactivate();
    /// Offline activation: writes this machine's device request to a file the customer
    /// carries to a connected machine (Outcome code kRequestSaved), then imports the
    /// licence file they bring back. File IO runs on the worker too.
    void saveOfflineRequest(const juce::File& to);
    void importLicenseFile(const juce::File& from);
    /// Activation by account: asks for a code (View::signIn), which the customer
    /// approves in the browser; the worker then polls, and an approval activates.
    void signInWithAccount();
    /// Stops waiting for the approval.
    void cancelAccountSignIn();
    /// Opts in to (or out of) beta updates on this computer, and checks again at once.
    void setBetaUpdates(bool on);

    /// Outcome codes of the module's own.
    static constexpr const char* kPreferenceNotSaved = "PREFERENCE_NOT_SAVED";
    static constexpr const char* kRequestSaved = "REQUEST_SAVED";
    static constexpr const char* kRequestNotWritten = "REQUEST_NOT_WRITTEN";
    static constexpr const char* kFileNotRead = "LICENSE_FILE_NOT_READ";

  private:
    using Command = std::function<Outcome(Licensing&, std::int64_t nowMs)>;

    /// The default constructor's backend factory.
    static BackendFactory defaultFactory();

    void run() override;
    struct Queued {
        Action action = Action::None;
        Command run;
    };

    void enqueue(Action action, Command command);
    void publish(Licensing& licensing, const Outcome* commandOutcome, Action action = Action::None);
    /// Publishes again when the screens' words have changed with time alone since the last
    /// View (or the clock went back), so View::nowUnix is never stale for them.
    void republishWhenDue(Licensing& licensing);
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

    BackendFactory factory_;
    std::mutex backendMutex_;
    std::unique_ptr<Backend> backend_; // made and used by the worker; cancel() under the mutex
    std::atomic<LicenseState> published_{LicenseState::Loading};
    std::atomic<std::int64_t> publishedLostAt_{0};
    std::atomic<bool> started_{false};
    std::atomic<bool> ticking_{false};
    std::atomic<std::uint32_t> notices_{0};
    std::mutex queueMutex_;
    std::deque<Queued> queue_; // guarded by queueMutex_
    // busy is worked out where the view lands, on the message thread: a view the worker posted
    // before a command was asked for must not clear the busy that command set.
    std::uint64_t enqueued_ = 0;  // message thread: commands asked for
    std::uint64_t completed_ = 0; // worker: commands run
    juce::WaitableEvent wake_;
    View view_;                         // message thread
    Outcome lastOutcome_;               // worker
    Action lastAction_ = Action::None;  // worker
    std::int64_t lastAt_ = 0;           // worker
    std::int64_t viewAt_ = 0;           // worker: the last View's nowUnix
    std::int64_t viewDueAt_ = kNever;   // worker: when the last View's words change
    std::optional<UpdateCheck> update_; // worker
    std::int64_t nextUpdateCheck_ = 0;  // worker, Unix seconds
    std::string updateFor_;             // worker: the licence update_ was checked for
    std::string borrowingOffFor_;       // worker: the licence a borrow was refused for
    bool betaUpdates_ = false;          // worker: the customer's opt-in
    std::string buyUrl_;                // worker: PluginConfig::buyUrl
    bool trialOffered_ = true;          // worker: the build has a trial, and the server agrees
    bool migrationSettled_ = true;      // worker: Backend::migrationSettled(), as of the start
    bool migrating_ = false;            // worker: migrateIfDue() is sending
    DeviceIdentity device_;             // worker: describeDevice(), at the start
    std::string storageFailure_;        // worker: the last storage failure's code
    std::int64_t storageFailureAt_ = 0; // worker
    std::uint64_t callsShown_ = 0;      // worker: the calls the last View carried
    std::uint64_t callsLogged_ = 0;     // worker: the calls given to the sink
    std::optional<LicenseState> stateLogged_;       // worker: the state given to the sink
    bool hasSink_ = false;                          // worker: the build has an onDiagnostic
    std::function<void(const juce::String&)> sink_; // message thread; empty once it threw

    JUCE_DECLARE_WEAK_REFERENCEABLE(LicenseController)
};

} // namespace afterglow::juce_adapter
