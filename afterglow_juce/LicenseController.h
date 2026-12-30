/// @file LicenseController.h
/// Headless licence controller: one per plugin binary in a process (each format is its own
/// binary with hidden symbols, so formats share the licence *file*, not this object). Every
/// instance of the plugin reaches it through juce::SharedResourcePointer.
///
/// It owns afterglow-core's Licensing (licensing.hpp) on one worker thread, the
/// only thread that touches it:
/// - start() (from PluginSession::prepare and the screens once they show, never a constructor:
///   scan safety) starts the worker, which loads the licence file and ticks: at once, then when
///   nextTickUnix() passes and at least every kTickMs, so another format's activation is seen. It
///   also wakes when the screens' words change with time alone (a borrow's end, a trial's day), and
///   publishes.
/// - The UI's commands (activate, trial, deactivate, ...) are queued from the message thread
///   and run on the worker in order; busy() is true until the last one has run.
/// - After each step the worker publishes the snapshot to two lock-free atomics, which
///   PluginSession reads on the audio thread, and posts a View to the message thread
///   (MessageLink.h), which then broadcasts a change.
/// - A listener may destroy the controller, as an editor's does when the host closes it. With
///   JUCE 7 and several listeners it must do so later (MessageManager::callAsync): that
///   ChangeBroadcaster goes on through its list.
/// - The destructor (the last instance closing) may run on any thread. It cancels the request in
///   flight, has the worker give a floating seat back within kShutdownReleaseMs (an ordinary
///   lease, never a borrowed seat, which is held offline until its borrow ends), and waits for
///   the worker, as the binary may be unloaded next: up to kCloseMs. A worker still inside a hook
///   of the seller's then is let go: it owns all it touches (LicenseWorker.h), changes nothing
///   any more, and the binary stays loaded for it.
#pragma once

#include "Backend.h"
#include "MessageLink.h"
#include "UpdateDownload.h"

#include <afterglow/content.hpp>
#include <afterglow/coverage.hpp>
#include <afterglow/licensing.hpp>
#include <afterglow/platform/closable_thread.hpp>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>

namespace afterglow::juce_adapter {

namespace detail {
class LicenseWorker; // what runs on the controller's thread (LicenseWorker.h)
class ScreenPreview; // the previews' access to made-up Views (ScreenPreview.h)
} // namespace detail

/// What the UI shows: a copy made on the worker, read on the message thread.
/// What the customer last asked for, so the screen can say how it went ("Checked at 14:32").
enum class Action {
    Nothing,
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
    Outcome last;                        ///< The last command's outcome (Idle before the first).
    Action lastAction = Action::Nothing; ///< The command that answered last.
    std::int64_t lastAtUnix = 0;         ///< When it answered, Unix seconds.
    bool seatGivenBack = false;          ///< Licensing::seatGivenBack().
    bool clockBehind = false;            ///< Licensing::clockBehind(): Expired by the clock guard.
    /// Licensing::serviceProblem(): why the licence server won't check a licence for this build
    /// ("CLIENT_UPGRADE_REQUIRED": it is too old; "INVALID_API_KEY": its publishable key was
    /// revoked), so the licence in hand runs on only to the end of its token. Empty when it does.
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
    /// The build's publishable key is a test key: the licence window says "Test mode".
    bool testMode = false;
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
    [[nodiscard]] bool hasEntitlement(std::string_view code) const noexcept {
        return claims && allowsNewSession(snapshot) &&
               afterglow::detail::listsEntitlement(*claims, code);
    }
    /// Whether the licence in hand covers this build (coverage.hpp): pass the plugin's version
    /// (JucePlugin_VersionString) and the release date compiled into it. True without a
    /// licence, which limits nothing; ask the state whether it may play. The plugin decides
    /// what an uncovered build means, such as an upgrade offer; the SDK never silences audio
    /// for it.
    [[nodiscard]] bool coversBuild(std::string_view version,
                                   std::int64_t releaseDateUnix) const noexcept {
        return !claims || afterglow::coversBuild(*claims, version, releaseDateUnix);
    }
};

/// Owns the licence state for this binary and broadcasts changes to the UI.
class LicenseController : public juce::ChangeBroadcaster {
  public:
    static_assert(std::atomic<LicenseState>::is_always_lock_free,
                  "the audio thread reads the published state");

    /// How often the worker ticks at least.
    static constexpr int kTickMs = 60'000;
    /// How long shutdown waits to give a floating seat back.
    static constexpr int kShutdownReleaseMs = 2'000;
    /// The most the destructor waits for the worker: long enough for what closing needs, and the
    /// limit for a hook of the seller's that is still running (PluginConfig).
    static constexpr int kCloseMs = 6'000;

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
    Snapshot published() const noexcept;

    /// Increments whenever a transition asks for a notice. The UI remembers the last value it
    /// showed, so a notice cannot be lost when ChangeBroadcaster coalesces messages.
    std::uint32_t noticeSerial() const noexcept;

    /// True while the worker is in its own check (Licensing::tick), which may be waiting on
    /// the server: unlike a command, it doesn't make the View busy. From any thread. For code
    /// that waits for the licence to settle, which must not take the moment before a check's
    /// answer for it: a refused connection takes Windows about two seconds.
    bool ticking() const noexcept;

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
    friend class detail::LicenseWorker; // posts what it finds: show(), showDownload()
    using Command = std::function<Outcome(Licensing&, std::int64_t nowMs)>;

    /// The default constructor's backend factory.
    static BackendFactory defaultFactory();

    void enqueue(Action action, Command command);
    /// The worker's View, on the message thread; commandsRun: how many commands it follows.
    void show(View view, std::uint64_t commandsRun);
    /// The download has moved on.
    void showDownload();
    /// The worker ended early: the View says why, and so does every command from now on.
    void stopped(std::string_view code);
    /// Tells the listeners soon, once for whatever changes until then. In place of
    /// sendChangeMessage(), whose message can't tell when the controller has gone meanwhile on
    /// another thread.
    void changed();

    const std::shared_ptr<detail::MessageLink<LicenseController>> link_;
    const std::shared_ptr<detail::LicenseWorker> worker_;
    platform::ClosableThread thread_; // runs worker_
    std::atomic<bool> started_{false};
    // The message thread's alone. busy is worked out where the view lands: a view the worker
    // posted before a command was asked for must not clear the busy that command set.
    std::uint64_t enqueued_ = 0; // commands asked for
    bool changePosted_ = false;  // changed()'s message is on its way
    std::string_view stopped_;   // the worker's end, as an outcome code: it answers nothing more
    View view_;
};

} // namespace afterglow::juce_adapter
