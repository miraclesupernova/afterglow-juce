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

#include "Backend.h"
#include "UpdateDownload.h"

#include <afterglow/content.hpp>
#include <afterglow/coverage.hpp>
#include <afterglow/licensing.hpp>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string_view>

namespace afterglow::juce_adapter {

namespace detail {
class ScreenPreview; // the previews' access to made-up Views (ScreenPreview.h)
} // namespace detail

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
    SkipUpdate,
    Download, ///< Asks for the update's link; its progress is View::download, not an outcome.
};

/// Whom the licence in use is for, as the seller gave it: for a plugin's own "Licensed to"
/// line. Personal data: show it to the customer, never log it or send it anywhere.
struct LicenseHolder {
    juce::String name;  ///< Empty when the seller gave no name.
    juce::String email; ///< Empty when the email was too long to carry.
    /// "Jane Doe (jane@example.com)", or whichever of the two there is.
    juce::String toString() const {
        if (name.isEmpty() || email.isEmpty()) {
            return name.isEmpty() ? email : name;
        }
        return name + " (" + email + ")";
    }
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
    /// Licensing::serviceProblem(): the code with which the licence server refuses this build
    /// itself ("INVALID_API_KEY": its publishable key was revoked), so the licence in hand
    /// can't be checked and runs on only to the end of its token. Empty when there is none.
    std::string serviceProblem;
    /// Licensing::borrowHeldUntil(): this computer's borrow counts on the server until then,
    /// given back early or not, and only the seller can remove the computer sooner.
    std::int64_t borrowHeldUntil = 0;
    /// When the worker made this View, on the backend's clock (the one Licensing decides by),
    /// Unix seconds: the screens date everything by it, never by the wall clock, so what they
    /// show agrees with the licence logic. The worker publishes again whenever the screens'
    /// words would change with time alone (nextScreenChange), so it is never stale for them, and
    /// at least hourly, when the token behind it is verified again.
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
    /// The offered version the customer chose to skip on this computer: not offered again.
    std::string skippedVersion;
    /// The update's download into the Downloads folder (LicenseController::downloadUpdate).
    DownloadView download;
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
    /// Whom the licence in use is for, from its signed token, so it works offline and after an
    /// offline activation too. Nothing when no licence is in use (its state lets no new
    /// session play), for a trial or a licence the seller gave no owner, and for one whose
    /// owner's data was erased; an older server sends no owner either.
    std::optional<LicenseHolder> licensedTo() const {
        if (!claims || !claims->valid || claims->trial || !allowsNewSession(snapshot) ||
            (claims->customerName.empty() && claims->customerEmail.empty())) {
            return std::nullopt;
        }
        return LicenseHolder{juce::String::fromUTF8(claims->customerName.c_str()),
                             juce::String::fromUTF8(claims->customerEmail.c_str())};
    }

    /// Whether the licence in use grants entitlement code (coverage.hpp): false without one, or
    /// when its state lets no new session play (expired, revoked, unlicensed). The plugin
    /// decides what a missing entitlement means, such as a feature hidden; the SDK never
    /// silences audio for it. An add-on paid by the month stops here at its own end, online or
    /// not, within a minute: the worker publishes a new View then.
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
    /// the server: unlike a command, it doesn't make the View busy. From any thread. For code
    /// that waits for the licence to settle, which must not take the moment before a check's
    /// answer for it: a refused connection takes Windows about two seconds.
    bool ticking() const noexcept { return ticking_.load(std::memory_order_acquire); }

    /// The diagnostics report (diagnosticsReport()) of the latest View, to paste into a
    /// message to support. Message thread only.
    juce::String diagnostics() const;

    /// The latest View. Message thread only.
    const View& view() const noexcept {
        JUCE_ASSERT_MESSAGE_THREAD
        return view_;
    }

    /// Whom the licence in use is for (View::licensedTo()), for a "Licensed to" line in the
    /// plugin's own settings. Message thread only; listen for changes to show a new one.
    std::optional<LicenseHolder> licensedTo() const { return view().licensedTo(); }

    /// Opens content the seller sealed with `afterglow content seal`. Any thread but the audio
    /// one: it allocates, decrypts the whole file, and waits up to kContentWaitMs for the
    /// licence file's first read (never for the network). Locked until a licence is in use:
    /// call it again when this controller broadcasts a change. A key the licence hasn't brought
    /// yet is asked for, at most hourly. Once a licence has brought the
    /// keys they stay until the plugin closes, so a later refusal never takes content away
    /// from a session.
    OpenedContent openContent(const void* data, std::size_t size) const;
    /// How long openContent() waits for the licence file, once start() was called.
    static constexpr int kContentWaitMs = 1'000;

    /// Commands for the UI: queued, run on the worker in order. Message thread.
    void activate(const juce::String& serial);
    /// news: the trial screen's box to get the seller's news, ticked (sent only with an email).
    void startTrial(const juce::String& email, TrialOptions options = {});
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
    /// Downloads the offered update's installer for this computer into Downloads
    /// (View::download). Nothing when the offer has none: the screen opens the portal then.
    void downloadUpdate();
    /// Ends the download under way. Any thread.
    void cancelDownload();
    /// Stops offering this version on this computer, for every format (View::skippedVersion).
    void skipUpdate();

    /// Outcome codes of the module's own.
    static constexpr const char* kPreferenceNotSaved = "PREFERENCE_NOT_SAVED";
    static constexpr const char* kRequestSaved = "REQUEST_SAVED";
    static constexpr const char* kRequestNotWritten = "REQUEST_NOT_WRITTEN";
    static constexpr const char* kFileNotRead = "LICENSE_FILE_NOT_READ";

  private:
    friend class detail::ScreenPreview; // shows made-up Views for previewScreens()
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
    /// Adds the keys the licence brings to those openContent() uses. Worker.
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
    mutable std::mutex contentMutex_;
    mutable std::condition_variable contentReady_;
    mutable std::atomic<bool> keyWanted_{false}; // content waits for a key no answer brought yet
    std::vector<ContentKey> contentKeys_;        // guarded by contentMutex_; only ever added to
    bool contentRead_ = false; // guarded by contentMutex_: the licence file was read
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
    std::int64_t viewDueAt_ = kNever;   // worker: when the last View is due again
    std::optional<UpdateCheck> update_; // worker
    std::int64_t nextUpdateCheck_ = 0;  // worker, Unix seconds
    std::string updateFor_;             // worker: the licence update_ was checked for
    std::string borrowingOffFor_;       // worker: the licence a borrow was refused for
    bool betaUpdates_ = false;          // worker: the customer's opt-in
    std::string buyUrl_;                // worker: PluginConfig::buyUrl
    std::string skippedVersion_;        // worker: Backend::skippedVersion()
    std::unique_ptr<detail::UpdateDownload>
        download_;                      // made with the controller; reset first at its end
    bool trialOffered_ = true;          // worker: the build has a trial, and the server agrees
    bool migrationSettled_ = true;      // worker: Backend::migrationSettled(), as of the start
    bool migrating_ = false;            // worker: migrateIfDue() is sending
    DeviceIdentity device_;             // worker: describeDevice(), of the last View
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
