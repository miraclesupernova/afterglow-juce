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
///   means another format deactivated this device. A new seat whose file could not be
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
///   is from the server's (the skew, kept in memory), and expiry, grace and the call plan run
///   on this machine's clock less the skew. A clock running fast or slow thus neither drops a
///   denial nor ends or stretches a licence, and does not make every tick a call. Without a
///   fresh answer yet (a launch offline), the skew is zero: only this machine's clock is known.
#pragma once

#include "afterglow/api_client.hpp"
#include "afterglow/clock_guard.hpp"
#include "afterglow/license_cache.hpp"
#include "afterglow/license_state.hpp"
#include "afterglow/ports.hpp"
#include "afterglow/schedule.hpp"
#include "afterglow/token.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace afterglow {

/// How long a writer waits for the licence file's lock.
constexpr int kLockTimeoutMs = 2'000;
/// The longest serial the server reads, in characters (code points).
constexpr std::size_t kMaxSerialCharacters = 128;

/// Outcome codes of the SDK's own, beside the API's result and error codes.
namespace outcome {
constexpr std::string_view kBadConfig = "BAD_CONFIG";       ///< validConfig() fails: a build bug.
constexpr std::string_view kNoDeviceId = "NO_DEVICE_ID";    ///< No usable machine ID.
constexpr std::string_view kNoLicense = "NO_LICENSE";       ///< Nothing to validate or free.
constexpr std::string_view kUnreadable = "FILE_UNREADABLE"; ///< The licence file was not read.
constexpr std::string_view kNoEntropy = "NO_ENTROPY";       ///< No random bytes for a nonce.
constexpr std::string_view kFileInvalid = "LICENSE_FILE_INVALID"; ///< Not a file for this request.
constexpr std::string_view kNoRequest = "NO_OFFLINE_REQUEST";     ///< No device request to answer.
constexpr std::string_view kNotSaved = "FILE_NOT_SAVED"; ///< The licence file was not written.
/// An earlier version's licence file empty or over kMaxLegacyLicenseBytes: not sent.
constexpr std::string_view kLegacySize = "LEGACY_LICENSE_SIZE";
/// An approved activation by account whose token did not verify (often this computer's clock):
/// the server used the grant, so polling again would only say it expired.
constexpr std::string_view kNotTrusted = "ACTIVATION_NOT_TRUSTED";
} // namespace outcome

/// How this computer is identified (fingerprint.hpp): what diagnostics show of it, never the
/// machine ID, the seller's ID or the computer's name.
struct DeviceIdentity {
    /// What the device ID is derived from.
    enum class Basis {
        Platform,     ///< The platform's machine ID ("agd1_").
        Seller,       ///< The seller's own ID, from Fingerprint::sellerId ("agp1_").
        ComputerName, ///< The computer's name, the seller's fallback ("agn1_").
    };
    enum class Problem {
        None,        ///< deviceId is set.
        NoMachineId, ///< The platform gave none.
        Unusable,    ///< Malformed, or a placeholder many machines share.
        BadConfig,   ///< The build's configuration is invalid (BAD_CONFIG): no ID to derive.
    };
    std::string deviceId;    ///< "agd1_..." (or agp1_, agn1_), or empty with a problem.
    std::string platform;    ///< "macos", "windows", "linux".
    std::string_view source; ///< machineIdSource(platform), or what basis names.
    int spec = 0;            ///< kFingerprintSpec.
    Basis basis = Basis::Platform;
    Problem problem = Problem::None; ///< About basis: why it gave no ID.
    /// With Basis::ComputerName: why the platform's machine ID wasn't used.
    Problem platformProblem = Problem::None;
};

/// The ports a Licensing object uses. Each must outlive it.
struct LicensingPorts {
    Transport& transport;
    Storage& storage;
    Lock& lock;
    Clock& clock;
    Fingerprint& fingerprint;
    Entropy& entropy;
};

/// What one call did, for the controller and the UI.
struct Outcome {
    enum class Kind {
        Ok,          ///< Done: a valid token, or a release or deactivation.
        Denied,      ///< The server answered with a denial; code says which.
        Refused,     ///< The server refused the request (4xx, or a seat its policy doesn't
                     ///< give: BORROWING_NOT_ALLOWED, LICENSE_NOT_FLOATING); code says which.
                     ///< The licence in hand stays as it is.
        Unreachable, ///< No usable answer; try again later. code says why when the server did
                     ///< ("RATE_LIMITED": too many calls, wait a minute; "INVALID_API_KEY":
                     ///< it refuses this build's key), else it is empty.
        Failed,      ///< A local failure; code is one of outcome::.
        Idle,        ///< Nothing was due.
        Waiting,     ///< Activation by account: not approved yet (code says which wait).
    };
    Kind kind = Kind::Idle;
    std::string code;      ///< "VALID", a denial or error code, or an outcome:: code.
    Transition transition; ///< What the state did (changed is false when nothing did).
    /// A tick that polled activation by account: the UI shows its outcome (approved, denied,
    /// expired) as it would a command's.
    bool accountSignIn = false;
    /// release() of a borrowed seat: the server keeps counting it until then, the borrow's
    /// end (server time, Unix seconds), so others can use it only from then. 0: the seat is
    /// free for others now.
    std::int64_t seatFreesAtUnix = 0;
    /// Refused with DEACTIVATION_LIMIT: when the month's deactivations start again (Unix
    /// seconds, UTC); 0 when the server did not say.
    std::int64_t resetsAtUnix = 0;
};

/// Activation by account in progress: what the plugin shows while the customer
/// approves in the browser.
struct AccountSignIn {
    std::string userCode;                ///< "KQ7-4MX".
    std::string verificationUri;         ///< The approval page.
    std::string verificationUriComplete; ///< With the code: open it, or offer to copy it.
    std::int64_t expiresAtUnix = 0;      ///< When the code stops working.
};

/// A device request for an air-gapped machine (offline_file.hpp), and how making it went.
struct OfflineRequest {
    Outcome outcome;  ///< Ok; FILE_NOT_SAVED when only this run remembers its nonce.
    std::string text; ///< The request file's text, for the customer to carry; empty on failure.
};

/// One product's licence on this device.
class Licensing {
  public:
    /// Cheap: no IO until load().
    Licensing(ApiConfig config, LicensingPorts ports);

    /// Reads the licence file and resolves Loading (or, for a floating licence whose lease
    /// ended, leaves it to the first tick()'s lease).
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
    Outcome startTrial(std::string_view email, std::int64_t nowMs, bool news = false);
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
    /// (Idle, no call).
    Outcome releaseOnClose(std::int64_t nowMs);
    /// Frees this device's seat and forgets the licence.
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
    /// file another format has written since wins instead.
    bool unsaved() const noexcept { return unsaved_; }
    /// The verified token in hand: what the UI shows (trial end, entitlements, coverage).
    const std::optional<Claims>& claims() const noexcept { return claims_; }
    const std::string& licenseId() const noexcept { return licenseId_; }
    /// A floating seat given back on purpose (release()), not lost to others: the UI says
    /// so, and no seat is taken until lease().
    bool seatGivenBack() const noexcept { return released_; }
    /// The licence is Expired because this computer's clock is behind (the clock guard
    /// tripped), not because it ended: the UI asks the customer to set the clock right or
    /// connect once. A fresh answer from the server clears it.
    bool clockBehind() const noexcept {
        return clockBehind_ && snapshot_.state == LicenseState::Expired;
    }
    /// The code with which the server last refused this build itself, not the licence: its
    /// publishable key was revoked, or is not the server's ("INVALID_API_KEY",
    /// "API_KEY_KIND_NOT_ALLOWED", "MISSING_CREDENTIALS"). Such an answer is Unreachable: the
    /// licence in hand goes on as it does offline, to the end of its token, and cannot be
    /// checked again until the customer installs a build with a working key. The first one,
    /// with a licence in hand, asks for a notice (Transition::showNotice). Empty otherwise,
    /// and again once the server answers about the licence.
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
        std::int64_t expiresAt = 0;  ///< Unix seconds.
        std::int64_t nextPollAt = 0; ///< Unix seconds.
    };
    Outcome pollGrant(std::int64_t nowMs);

    bool ensureClient();
    void apply(EventKind kind, std::int64_t nowMs, Outcome& out);
    void apply(const Event& event, Outcome& out);
    /// What an answer does. sentAt: this machine's clock when the request left, which the
    /// skew is measured from (the server signs after it): an answer held on the way can only
    /// make the plugin think it later, never earlier.
    void answer(Op op, const Answer& a, std::int64_t sentAt, std::int64_t nowMs, Outcome& out);
    /// A VALID validation of a licence held by an offline file that ends later than the answer:
    /// the file's token stays in hand (see the file comment).
    bool keepsOfflineFile(Op op, const Claims& fresh) const noexcept;
    /// Keeps the server's refusal of this build (serviceProblem()), and asks for a notice at
    /// the first one about a licence in hand.
    void noteBuildRefusal(const std::string& code, Outcome& out);
    void scheduledCall(std::int64_t nowMs, Outcome& out);
    void call(bool validate, std::int64_t nowMs, Outcome& out);
    void checkTime(std::int64_t nowMs, Outcome& out);
    /// Moves the mark on by what the monotonic clock says has passed (clock_guard.hpp).
    void keepPace(std::int64_t nowMs);
    /// Moves the mark on to the licence file's stamp, until a fresh answer in this process has
    /// measured the clock (clock_guard.hpp).
    void foldStamp();
    bool persist(bool newSeat);
    /// The new seat in hand did not reach the file: remembers what the file holds now, so a
    /// later tick can tell that older file from one another format writes after.
    void keepUnsaved();
    /// Whether the file's bytes are still those the unsaved seat failed to replace.
    bool stillStale(const std::string& bytes);
    void sync(std::int64_t nowMs, Outcome& out);
    void adopt(const LicenseCache& file);
    /// What a token read back from the file must be about.
    Expect storedExpect(const std::string& licenseId) const;
    std::optional<Claims> verifyStored(const std::string& token,
                                       const std::string& licenseId) const;
    /// load() with a stored token that failed only because it was issued ahead of this clock:
    /// false when there is none.
    bool loadIssuedAhead(std::int64_t nowMs, Outcome& out);
    /// Whether a stored token would still play but for the clock: a valid answer that had
    /// not ended by the guard's mark, the latest time this device has seen.
    bool wouldPlay(const Claims& claims) const noexcept;
    /// The clock guard tripped. blame: the clock, not an end or a denial, is why the licence
    /// stops (clockBehind()).
    void clockRolledBack(bool blame, std::int64_t nowMs, Outcome& out);
    void forget();
    ScheduleInput scheduleInput() const noexcept;
    /// The server's time as this machine's clock says it, less the skew.
    std::int64_t serverNow() const noexcept;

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
    bool floating_ = false;
    bool released_ = false;
    bool confirmNow_ = false;
    bool clockBehind_ = false;   ///< The clock guard expired the licence (see clockBehind()).
    std::string pendingRequest_; ///< The last device request's nonce.
    std::optional<PendingGrant> grant_; ///< Activation by account in progress.
    bool unsaved_ = false;       ///< The seat in hand never reached the file (the lock was busy).
    std::string serviceProblem_; ///< See serviceProblem().
    /// With unsaved_: the file's bytes when the write failed (empty: no file), and whether
    /// they could be read then.
    std::string staleFile_;
    bool staleKnown_ = false;
    std::int64_t highWater_ = 0;
    std::int64_t savedHighWater_ = 0; ///< The mark last written to the licence file.
    ClockPace pace_;                  ///< The wall clock against the monotonic one.
    bool skewMeasured_ = false;       ///< A live answer in this process measured the skew.
    int failures_ = 0;
    std::int64_t lastFailureAt_ = 0;
    std::int64_t skew_ = 0; ///< This clock less the server's, from the last fresh answer.
    /// A borrowed seat's end, server time; 0 if none. Kept when the seat is given back early,
    /// since the server counts it until then.
    std::int64_t borrowedUntil_ = 0;
};

} // namespace afterglow
