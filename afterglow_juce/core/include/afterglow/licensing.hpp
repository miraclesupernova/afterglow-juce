/// @file licensing.hpp
/// One product's licence on this device: the licence file, the client API and the state
/// machine, joined. afterglow_juce's LicenseController owns one per plugin binary and calls
/// it from its background thread; nothing here is thread-safe or audio-thread safe.
///
/// - load() reads the licence file (no network: safe while a host scans). tick() does what
///   is due: it re-reads the file, checks the clock, ends what expired and makes the call
///   the schedule (schedule.hpp) plans. Call tick() right after load(), then whenever
///   nextTickUnix() passes and at least every minute, so another format's activation or
///   deactivation is seen.
/// - Answers to this object's own requests are fresh; tokens read from the file are not
///   (license_state.hpp): a file can resolve Loading or bring a newer denial, never lift one.
/// - The licence file is written under the Lock. An activation or a trial (a new seat and
///   credential) replaces it. Any other answer only updates a file that still holds the
///   same licence and credential: another format may have activated again (which rotates
///   the credential) or deactivated, and its file wins. A file that disappears
///   means another format deactivated this device, unless the same seat's file comes back; a
///   file spoilt on disk is written again. A new seat whose file could not be
///   written (FILE_NOT_SAVED) is kept and written at a later tick, unless another format's
///   file has appeared meanwhile.
/// - An activation's or a trial's denial (a wrong serial, TRIAL_USED) leaves the licence in
///   hand alone; the Outcome says why.
/// - A licence imported from an offline file keeps the file's token while the server's answers
///   are VALID and end sooner (a machine online for an afternoon still plays offline for the
///   rest of the file); the answer's decision time moves the schedule on. Any denial replaces
///   it.
/// - The clock guard's mark is the latest fresh token's iat, advanced as time passes (by the
///   wall clock, by the monotonic time nowMs counts and by the licence file's stamp, see
///   clock_guard.hpp) and saved with the file at least hourly, and at once when it trips. A
///   clock behind it applies ClockRolledBack, as does a stored token that fails only because
///   it was issued ahead of this clock; clockBehind() then tells the UI why the licence shows
///   as expired. nowMs must therefore come from one monotonic clock for the object's life.
/// - Time is the server's: each fresh answer measures how far this machine's clock
///   is from the server's (the skew), and expiry, grace and the call plan run
///   on this machine's clock less the skew. A clock running fast or slow thus neither drops a
///   denial nor ends or stretches a licence, and does not make every tick a call. Without a
///   fresh answer yet (a launch offline), the skew is zero, unless this clock is behind the
///   file's mark and the file says it was behind the server's (license_cache.hpp, Clock-Behind).
/// - The token in hand is verified again while the plugin runs (kRecheckMs), not only when it
///   arrives: what the state machine says never outlives the signature it came from by more.
#pragma once

#include "afterglow/api_client.hpp"
#include "afterglow/clock_guard.hpp"
#include "afterglow/content.hpp"
#include "afterglow/license_cache.hpp"
#include "afterglow/license_state.hpp"
#include "afterglow/outcome.hpp"
#include "afterglow/ports.hpp"
#include "afterglow/schedule.hpp"
#include "afterglow/token.hpp"
#include "afterglow/trial.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace afterglow {

/// How long a writer waits for the licence file's lock.
constexpr int kLockTimeoutMs = 2'000;
/// The same once the host is closing the plugin (releaseOnClose()): the host waits for it.
constexpr int kClosingLockTimeoutMs = 250;
/// How often tick() verifies the token in hand again (monotonic milliseconds).
constexpr std::int64_t kRecheckMs = 60 * 60 * 1000;
/// The longest serial the server reads, in characters (code points).
constexpr std::size_t kMaxSerialCharacters = 128;

/// The ports a Licensing object uses. Each must outlive it.
struct LicensingPorts {
    Transport& transport;
    Storage& storage;
    Lock& lock;
    Clock& clock;
    Fingerprint& fingerprint;
    Entropy& entropy;
};

/// One product's licence on this device.
class Licensing {
  public:
    /// Cheap: no IO until load().
    Licensing(ApiConfig config, LicensingPorts ports);

    /// Reads the licence file and resolves Loading (or, for a floating licence whose lease
    /// ended, leaves it to the first tick()'s lease). Failed with NO_DEVICE_ID when the machine
    /// ID could not be read: tick() and check() then try again, and read the file once it can be.
    Outcome load(std::int64_t nowMs);
    /// Does what is due. See the file comment.
    Outcome tick(std::int64_t nowMs);
    /// When tick() next has a call to make or an expiry to apply, Unix seconds.
    std::int64_t nextTickUnix() const noexcept;

    /// Asks the server about the licence in hand now (the UI's "check again"): validates a
    /// node-locked licence or a trial, renews a floating lease.
    Outcome check(std::int64_t nowMs);
    /// Takes a seat with a serial, replacing the licence in hand on success.
    /// A serial longer than kMaxSerialCharacters is refused here with "SERIAL_MALFORMED", the
    /// server's code for a serial it can't read, and nothing is sent.
    Outcome activate(std::string_view serial, std::int64_t nowMs);
    /// Takes a seat with the licence file an earlier version left on this computer,
    /// as activate() does with a serial: the seller's server says whether it is theirs. Failed
    /// with LEGACY_LICENSE_SIZE, and nothing sent, for an empty file or one over
    /// kMaxLegacyLicenseBytes.
    Outcome migrate(std::string_view license, std::int64_t nowMs);
    /// Starts or resumes this device's trial. email may be empty. news: the user agreed to get
    /// the seller's news at that address (an unticked box they ticked); ignored without an email.
    /// Spaces around the email are ignored, as the server does.
    /// An email that could not be an address (no "@", no domain) is refused here with
    /// "EMAIL_INVALID", the server's own code for one, and nothing is sent.
    /// While this computer has a licence that is no trial, ended or not, the answer is Refused
    /// with "LICENSE_HELD" and nothing is sent: the trial would take its place, here and in the
    /// file, and its serial would be needed to come back. Deactivate first, or activate it anew.
    Outcome startTrial(std::string_view email, std::int64_t nowMs,
                       const TrialOptions& options = {});
    /// Takes a floating seat now (after release(), or when the customer asks to retry).
    Outcome lease(std::int64_t nowMs);
    /// Holds the floating seat offline for up to seconds (0: the policy's most).
    Outcome borrow(std::int64_t seconds, std::int64_t nowMs);
    /// Gives the floating seat back, borrowed or not: the server frees it, and the licence file
    /// keeps no token, so no format plays on it or takes a seat again until lease(). Failed
    /// with FILE_NOT_SAVED when the file could not be written: the seat is free on the server
    /// while the file still holds its token.
    Outcome release(std::int64_t nowMs);
    /// The host is closing the plugin: gives an ordinary floating lease back on the server, so
    /// others can have it now, and leaves the licence file alone. Unlike release(), nothing is
    /// recorded as given back: the next launch, and any other format still running on this
    /// device, take a seat by themselves. A borrowed seat, or one given back already, is kept
    /// (Idle, no call). A seat still unsaved() is written first. The last call: from here the
    /// licence file's lock is waited for only briefly (kClosingLockTimeoutMs).
    Outcome releaseOnClose(std::int64_t nowMs);
    /// Frees this device's seat and forgets the licence. Failed with FILE_NOT_SAVED when the
    /// server freed the seat but the licence file could not be removed: this object holds no
    /// licence any more, and tick() goes on trying, since the next launch would read the file.
    /// Failed with SEAT_STILL_HELD when the licence is forgotten here too, but its activation had
    /// been replaced by another of this computer, whose seat only that one can free. Repeating a
    /// deactivation whose answer was lost is Ok.
    Outcome deactivate(std::int64_t nowMs);

    /// Offline activation, step 1: a device request with a fresh nonce, which is
    /// kept in the licence file so whichever format imports the answer can check it. A new
    /// request replaces the last one.
    OfflineRequest offlineRequest(std::int64_t nowMs);
    /// Step 2: the licence file the customer brought back. It must answer the pending request
    /// (its nonce, this device and product, an offline token); then it takes the seat like
    /// an activation. Its deadline is the file's end: no grace period on an air-gapped
    /// machine, and the clock guard trusts only this machine's own clock.
    Outcome importLicenseFile(std::string_view text, std::int64_t nowMs);

    /// Activation by account: asks the server for a code to show; then tick()
    /// polls it, and once the customer approves in the browser the poll activates as
    /// activate() does. A new sign-in replaces one in progress, cancelling its code.
    Outcome beginAccountSignIn(std::int64_t nowMs);
    /// Stops polling (the customer closed the screen) and tells the server, so the code ends
    /// now: its page says it expired, and an approval later activates nothing. The telling is
    /// best effort (one call, no retry): offline, the code still ends with its lifetime.
    void cancelAccountSignIn();
    /// The sign-in in progress, or nothing.
    std::optional<AccountSignIn> accountSignIn() const;

    /// The update check for the licence in hand: whether a newer release is
    /// offered to this plugin (its version from ApiConfig's DeviceDetails, its platform from
    /// the fingerprint port), and covered. Changes nothing. Refused with NO_LICENSE when there
    /// is none, NO_VERSION when the plugin did not say its version. channel "" is stable.
    UpdateCheck checkForUpdates(std::string_view channel = {});
    /// A link to an update's installer (from checkForUpdates()), for this device's seat.
    /// Changes nothing. Refused with NO_LICENSE when there is no licence and credential.
    DownloadLink downloadLink(std::string_view artifactId);

    const Snapshot& snapshot() const noexcept { return snapshot_; }
    /// The configuration it was built with: what diagnostics show of the build.
    const ApiConfig& config() const noexcept { return config_; }
    /// How this computer is identified. Reads the machine ID (the Fingerprint port), so call
    /// it on the worker. The first identity with a device ID is kept for this object's life:
    /// the ID requests carry and the one diagnostics show are then always the same, and the
    /// seller's resolver isn't asked again.
    DeviceIdentity describeDevice() const;
    /// The seat in hand isn't in the licence file yet (its lock was busy, or the write
    /// failed): a later tick() writes it, over a file that still holds what it held then. A
    /// file another format has written since wins instead. The same goes for a seat taken
    /// again, borrowed or given back.
    bool unsaved() const noexcept { return unsaved_ || saveOwed_; }
    /// The verified token in hand: what the UI shows (trial end, entitlements, coverage).
    const std::optional<Claims>& claims() const noexcept { return claims_; }
    const std::string& licenseId() const noexcept { return licenseId_; }
    /// The token claims() were read from, for a caller that verifies it for itself (verifyFor());
    /// empty without one. It is no secret from this computer's user, but keep it out of logs.
    const std::string& token() const noexcept { return token_; }
    /// The last valid token of the trial in hand; empty without one. While claims() deny this
    /// device its seat, it is what the trial still plays on (heldTrialEnd()).
    const std::string& trialToken() const noexcept { return trialToken_; }
    /// The server's time as this machine's clock says it, less the measured skew: what a
    /// token's times are compared with.
    std::int64_t serverNow() const noexcept;
    /// The keys to the seller's sealed content (content.hpp), newest first: those of the last
    /// answer that brought any for this seat, while the licence lets a new session play. Empty
    /// otherwise; what has been opened is the caller's to keep.
    std::vector<ContentKey> contentKeys() const;
    /// Some sealed content waits for a key: tick() asks hourly, not daily, until told otherwise.
    void wantContentKey(bool wanted) noexcept { keyWanted_ = wanted; }
    /// A floating seat given back on purpose (release()), not lost to others: the UI says
    /// so, and no seat is taken until lease().
    bool seatGivenBack() const noexcept { return released_; }
    /// The licence is Expired because this computer's clock is behind (the clock guard
    /// tripped), not because it ended: the UI asks the customer to set the clock right or
    /// connect once. A fresh answer from the server clears it.
    bool clockBehind() const noexcept {
        return clockBehind_ && snapshot_.state == LicenseState::Expired;
    }
    /// Why this build can't have its licence checked, though the server answers. One of:
    ///
    /// - the server refuses the build itself, whatever it asks: it is too old
    ///   (outcome::kUpgradeRequired), or its publishable key was revoked or is not the server's
    ///   ("INVALID_API_KEY", "API_KEY_KIND_NOT_ALLOWED", "MISSING_CREDENTIALS");
    /// - it refused a check the plugin makes by itself with any other error code (a 4xx), one
    ///   this version has never heard of too;
    /// - the token in its answer to such a check doesn't verify (outcome::kNotTrusted).
    ///
    /// No verdict on the licence: it goes on as it does offline, to the end of its token, and
    /// most likely can't be checked until the customer installs a newer build. The first such
    /// answer, with a licence in hand, asks for a notice (Transition::showNotice). No answer, a
    /// page from something in between, a 408, a 429 and a 5xx never set it. Empty once the
    /// server answers about the licence.
    const std::string& serviceProblem() const noexcept { return serviceProblem_; }
    /// The floating seat in hand is borrowed and its borrow has not ended: it is
    /// held offline, so closing the host must not give it back.
    bool borrowed() const noexcept;
    /// When this computer's borrow stops counting on the server, given back early or not
    /// (server time, Unix seconds); 0 when it holds none. Until then the server refuses to
    /// deactivate this computer (BORROWED_SEAT_HELD): only the seller can free it sooner.
    std::int64_t borrowHeldUntil() const noexcept;

  private:
    enum class Op { Activate, Trial, Validate, Lease, Borrow };

    struct PendingGrant {
        DeviceGrant grant;
        Moment answered;                ///< The last answer: the interval counts from it.
        std::int64_t expiresAtUnix = 0; ///< This machine's wall clock, to show.
        std::int64_t expiresAtMs = 0;   ///< Monotonic, to stop at.
    };
    std::int64_t grantDueIn() const noexcept; ///< Seconds until its next poll.
    Outcome pollGrant(std::int64_t nowMs);

    bool ensureClient();
    /// load() again, after one that failed for want of a machine ID. Whether it did.
    bool loadAgain(std::int64_t nowMs, Outcome& out);
    /// Removes the licence file if it still holds credential. False when it may still do.
    bool removeFile(const std::string& credential);
    /// The file says this clock was behind the server's: corrects it when the clock alone would
    /// look set back, until a live answer measures it.
    void takeClockBehind(const LicenseCache& file) noexcept;
    void apply(EventKind kind, std::int64_t nowMs, Outcome& out);
    void apply(const Event& event, Outcome& out);
    /// What an answer does. sentAt: this machine's clock when the request left. The
    /// server signs between that and now, so the skew is known within the time the call took.
    void answer(Op op, const Answer& a, std::int64_t sentAt, std::int64_t nowMs, Outcome& out);
    /// A VALID validation of a licence held by an offline file that ends later than the answer:
    /// the file's token stays in hand (see the file comment).
    bool keepsOfflineFile(Op op, const Claims& fresh) const noexcept;
    /// Keeps why the server won't check a licence for this build (serviceProblem()), and asks for
    /// a notice at the first such answer with a licence in hand.
    void noteBuildRefusal(const std::string& code, Outcome& out);
    void scheduledCall(std::int64_t nowMs, Outcome& out);
    void call(bool validate, std::int64_t nowMs, Outcome& out);
    void checkTime(std::int64_t nowMs, Outcome& out);
    /// Every kRecheckMs, while the state lets new sessions play: verifies the token in hand
    /// again, and ends the licence when it no longer vouches for it.
    void recheck(std::int64_t nowMs, Outcome& out);
    /// Moves the mark on by what the monotonic clock says has passed (clock_guard.hpp).
    void keepPace(std::int64_t nowMs);
    /// The moment a request sent at sentAt (wall clock) was answered; nowMs: as it was sent.
    Moment answeredAt(std::int64_t sentAt, std::int64_t nowMs);
    /// A call got no licence: the next waits (schedule.hpp).
    void noteFailure(std::int64_t sentAt, std::int64_t nowMs);
    std::int64_t secondsSinceSeen(const Moment& then) const noexcept;
    /// Moves the mark on to the licence file's stamp, until a fresh answer in this process has
    /// measured the clock (clock_guard.hpp).
    void foldStamp();
    /// Writes what is in hand: a new seat over anything, else merged with the file
    /// (licensing_save.cpp says how). False when the file could not be written, or is no longer
    /// this seat's.
    /// OwedSeat is NewSeat later: not over an activation another format wrote since.
    enum class Write { Merge, NewSeat, OwedSeat };
    bool persist(Write kind);
    LicenseCache inHand() const;
    /// The file as this seat's next write leaves it, or nothing when it isn't this seat's.
    std::optional<LicenseCache> mergedWith(const StoredBlob& blob) const;
    /// Whether token is a later word of the server about this seat than the one in hand.
    bool laterThanOurs(const std::string& token) const;
    /// The new seat in hand did not reach the file: remembers what the file holds now, so a
    /// later tick can tell that older file from one another format writes after.
    void keepUnsaved();
    /// Whether the file's bytes are still those the unsaved seat failed to replace.
    bool stillStale(const std::string& bytes);
    /// The file a seat still to be written would replace is not another activation's.
    bool stillOwed(const StoredBlob& blob);
    /// sync(), then whether there is a floating licence to ask about; out says so when not.
    bool syncSeat(std::int64_t nowMs, Outcome& out);
    /// Takes up what the file says since this object last read it.
    void sync(std::int64_t nowMs, Outcome& out);
    void takeTheirs(const LicenseCache& file, std::int64_t nowMs, Outcome& out);
    /// Writes what an earlier write owes the file. Whether that settles this sync().
    bool syncOwed(const std::string& bytes, const std::optional<LicenseCache>& file);
    /// The file, or the licence in it, is gone.
    void fileGone(std::int64_t nowMs, Outcome& out);
    bool holdsOurSeat(const std::optional<LicenseCache>& file) const noexcept;
    void adopt(const LicenseCache& file);
    /// Takes token in hand, with what it says (nothing when it can't be trusted now), and keeps
    /// or drops the trial token with it.
    void hold(const std::string& token, std::optional<Claims> claims);
    /// Whether the licence in hand is one a trial must not replace: not a trial, nor one the
    /// server says this device has no seat of.
    bool holdsBoughtLicense() const;
    /// The event the token in hand brings (licensing_events.hpp), or a trial it leaves running.
    Event eventInHand(bool newSeat, bool fresh, std::int64_t nowMs) const noexcept;
    /// When what is in hand stops playing, server time: its token's end, or that of the trial a
    /// denial leaves running. 0 when a denial leaves nothing.
    std::int64_t playsUntil() const noexcept;
    /// Whether the token just read from the file is an offline licence file's that another
    /// format imported, and newer than held, what this object knew of that licence before.
    bool importedElsewhere(const std::optional<Claims>& held) const noexcept;
    /// Takes the sealed content keys the file holds, or its token does (an older SDK's write
    /// keeps only the token).
    void takeContent(const LicenseCache& file);
    /// What a token read back from the file must be about.
    Expect storedExpect(const std::string& licenseId) const;
    std::optional<Claims> verifyStored(const std::string& token,
                                       const std::string& licenseId) const;
    /// The same, or a genuine denial of any age: it stands until the server's next word.
    std::optional<Claims> storedWord(const std::string& token, const std::string& licenseId) const;
    /// load() with a stored token that failed only because it was issued ahead of this clock:
    /// false when there is none.
    bool loadIssuedAhead(std::int64_t nowMs, Outcome& out);
    /// Whether something that ends then would still play but for the clock: it had not ended by
    /// the guard's mark, the latest time this device has seen.
    bool wouldPlayUntil(std::int64_t end) const noexcept { return highWater_ < end; }
    /// The clock guard tripped. blame: the clock, not an end or a denial, is why the licence
    /// stops (clockBehind()).
    void clockRolledBack(bool blame, std::int64_t nowMs, Outcome& out);
    void forget();
    ScheduleInput scheduleInput() const noexcept;

    ApiConfig config_;
    LicensingPorts ports_;
    std::optional<ApiClient> client_;
    mutable std::optional<DeviceIdentity> identity_; // describeDevice()'s first with an ID
    DeviceIdentity identify() const;                 // describeDevice(), uncached
    Snapshot snapshot_;
    std::string licenseId_;
    std::string credential_;
    std::string token_;
    std::optional<Claims> claims_;
    std::string trialToken_;     ///< See trialToken().
    std::int64_t trialEnds_ = 0; ///< heldTrialEnd() of token_ and trialToken_, last verified.
    std::string contentClaim_;   ///< The last content_keys claim given to this seat.
    bool floating_ = false;
    bool released_ = false;
    bool keyWanted_ = false; // wantContentKey()
    bool confirmNow_ = false;
    int lockWaitMs_ = kLockTimeoutMs;
    bool loadOwed_ = false;      ///< load() had no machine ID, or couldn't read the file.
    std::string removeOwed_;     ///< A freed seat's credential whose file could not be removed.
    bool clockBehind_ = false;   ///< The clock guard expired the licence (see clockBehind()).
    std::string pendingRequest_; ///< The last device request's nonce.
    bool requestOwed_ = false;   ///< This object made it, and the file never got it.
    std::string droppedSeat_;    ///< The credential held when the file went missing.
    bool fileReleased_ = false;  ///< released_ as the file last said.
    bool seatAsked_ = false;     ///< The customer is asking for a seat now: lease() or borrow().
    std::optional<PendingGrant> grant_; ///< Activation by account in progress.
    bool unsaved_ = false;       ///< The seat in hand never reached the file (the lock was busy).
    bool saveOwed_ = false;      ///< The seat is the file's, but not as it is now (unsaved()).
    std::string serviceProblem_; ///< See serviceProblem().
    /// With unsaved_ or saveOwed_: the file's bytes when the write failed (empty: no file), and
    /// whether they could be read then.
    std::string staleFile_;
    bool staleKnown_ = false;
    std::int64_t highWater_ = 0;
    std::int64_t savedHighWater_ = 0;   ///< The mark last written to the licence file.
    std::int64_t savedClockBehind_ = 0; ///< The file's Clock-Behind.
    std::vector<std::string> unknown_;  ///< The file's lines a newer SDK wrote for this seat.
    ClockPace pace_;                    ///< The wall clock against the monotonic one.
    bool skewMeasured_ = false;         ///< A live answer in this process measured the skew.
    std::int64_t recheckAtMs_ = 0;      ///< When recheck() verifies next, monotonic.
    int failures_ = 0;
    Moment failedAt_;             ///< With failures_: when the last one failed.
    std::int64_t retryAfter_ = 0; ///< The last answer's Answer::retryAfterSeconds.
    std::int64_t seenMs_ = 0;     ///< nowMs as last passed in.
    std::int64_t skew_ = 0;       ///< This clock less the server's, from the last fresh answer.
    /// A borrowed seat's end, server time; 0 if none. Kept when the seat is given back early,
    /// since the server counts it until then.
    std::int64_t borrowedUntil_ = 0;
};

} // namespace afterglow
