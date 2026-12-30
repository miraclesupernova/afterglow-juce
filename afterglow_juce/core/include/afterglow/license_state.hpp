/// @file license_state.hpp
/// The pure licensing state machine: (state, event) -> transition. No IO, no clock reads:
/// callers pass the time in (a monotonic millisecond counter, the same one everywhere).
///
/// Two layers, because one process hosts many plugin instances that start at different times:
///
/// - Snapshot (process-wide, one per product): the licence state, driven by apply(). The
///   controller in afterglow_juce feeds it server replies and timers.
/// - Session (one per plugin instance): latched when the instance starts. A session can turn
///   audio on mid-session (the customer activates). Denials (expiry, end of grace,
///   revocation, deactivation) apply to sessions started after them and never mute a running
///   one. The one exception is a lost floating lease: after
///   kLostLeaseCapMs the session mutes, and only while the host transport is stopped, so it
///   never cuts a recording or a bounce.
/// - A session that starts while the process is still Loading (reading the cached licence
///   file, a local read that never touches the network) passes audio while pending; the first
///   resolved state then decides once. A pending session still unresolved kMaxPendingMs after
///   its first audio block resolves as unlicensed, so a load that never finishes is never a
///   free licence; it still turns on if a licence arrives later. The timer starts at the
///   first block, not at construction: hosts construct every plugin while loading a project
///   and start the licence read (prepareToPlay) only afterwards.
///
/// Audio-thread rules: refreshSession() and sessionAudioEnabled() are noexcept,
/// allocation-free and lock-free. Nothing in this header throws; failures are values.
#pragma once

#include <cstdint>

namespace afterglow {

/// How long a session may stay pending, from its first audio block, before it resolves as
/// unlicensed.
constexpr std::int64_t kMaxPendingMs = 5'000;

/// How long a session started on a floating lease keeps audio after the lease is lost, before
/// it mutes at the next moment the transport is stopped.
constexpr std::int64_t kLostLeaseCapMs = 2LL * 60 * 60 * 1000;

/// Where the licence on this device stands.
enum class LicenseState {
    Loading,           ///< The cached licence file has not been read yet (process start).
    Unlicensed,        ///< No licence, no trial: audio is gated.
    Trial,             ///< Running a device-bound trial.
    Licensed,          ///< A valid token, refreshed within the check interval.
    GracePeriod,       ///< Offline past the refresh time but within grace_until.
    Expired,           ///< Licence or trial expired, grace ran out, or the clock was set back.
    Revoked,           ///< The server revoked or suspended the licence.
    FloatingLeased,    ///< Holding a floating seat lease.
    FloatingLeaseLost, ///< Lease renewal failed: running sessions keep audio up to the cap.
};

/// Things that happen to a licence.
enum class EventKind {
    CacheEmpty,       ///< The cached licence file was read and holds nothing usable.
    TrialStarted,     ///< A valid trial token (fresh: it also lifts an extended trial).
    Activated,        ///< The server returned a valid node-locked token.
    Validated,        ///< A validation (or the cached file) produced a valid token.
    ValidationFailed, ///< The network was unreachable during a scheduled validation.
    RefreshDue,       ///< The token is past its refresh time (validated_at + interval).
    GraceExpired,     ///< Now is past grace_until with no successful validation.
    Expired,          ///< The token's exp has passed, or the server said EXPIRED.
    Revoked,          ///< The server said REVOKED or SUSPENDED.
    LeaseAcquired,    ///< A floating lease was acquired or renewed.
    LeaseRenewFailed, ///< No seat: a lease ran out unrenewed, or NO_SEATS_AVAILABLE.
    Deactivated,      ///< The customer deactivated this device.
    LoadFailed,       ///< The cached licence file could not be read, or the read timed out.
    NotActivated,     ///< The server said NOT_ACTIVATED or TOO_MANY_ACTIVATIONS: no seat here.
    NotFound,         ///< The server said NOT_FOUND: the licence no longer exists.
    ClockRolledBack,  ///< checkClock() found the clock set back (see clock_guard.hpp).
};

/// An event plus the facts the transition needs.
struct Event {
    EventKind kind = EventKind::Validated; ///< What happened.
    bool floating = false;                 ///< True when the licence is floating.
    /// True when the token answers a request this process just made (its nonce matched).
    /// A token read back from the licence file is not fresh. Only a fresh token can lift a
    /// revocation, so a stale cached VALID token cannot undo one. An offline licence file that
    /// another format has just imported counts as fresh (Licensing::sync()). LeaseRenewFailed is
    /// fresh when it is the server's NO_SEATS_AVAILABLE: the licence is good, so it lifts too.
    bool fresh = false;
    std::int64_t nowMs = 0; ///< When it happened, on the caller's monotonic clock.
};

/// The current state plus anything the sessions need. Trivially copyable.
struct Snapshot {
    LicenseState state = LicenseState::Loading; ///< Current state.
    std::int64_t leaseLostAtMs = 0;             ///< When the state became FloatingLeaseLost.
};

/// The result of applying one event.
struct Transition {
    Snapshot next;           ///< The new snapshot.
    bool changed = false;    ///< True when the state changed.
    bool showNotice = false; ///< True when the UI should show a non-blocking notice.
};

/// Applies one event to a snapshot. Pure and deterministic. Never throws.
Transition apply(const Snapshot& current, const Event& event) noexcept;

/// Whether a session starting now may produce audio.
bool allowsNewSession(const Snapshot& snapshot) noexcept;

/// One plugin instance's latched permission. Trivially copyable.
struct Session {
    bool resolved = false;           ///< False while the process was still Loading.
    bool audioAllowed = false;       ///< Whether the session passes audio.
    bool pendingTimed = false;       ///< The pending timer is running (first block seen).
    std::int64_t pendingSinceMs = 0; ///< The first audio block of a pending session.
    bool onLease = false;            ///< Audio was granted by a floating lease.
    bool leaseLost = false;          ///< The lease it plays on is no longer held.
    std::int64_t leaseLostAtMs = 0;  ///< Since when (valid while leaseLost).
};

/// What the host tells a session on every block.
struct SessionInput {
    std::int64_t nowMs = 0;       ///< The caller's monotonic clock.
    bool transportPlaying = true; ///< False only when the host says it is stopped.
};

/// Starts a session for a new plugin instance from the current snapshot.
[[nodiscard]] Session startSession(const Snapshot& snapshot) noexcept;

/// Updates a running session after the snapshot changed or time passed. It may grant audio;
/// it removes it only from a session on a floating lease lost more than kLostLeaseCapMs ago,
/// and only while the transport is stopped. Audio-thread safe.
[[nodiscard]] Session refreshSession(const Session& session, const Snapshot& snapshot,
                                     const SessionInput& input) noexcept;

/// Whether this session may pass audio. Audio-thread safe.
[[nodiscard]] bool sessionAudioEnabled(const Session& session) noexcept;

/// A stable, human-readable name for logs and tests. Returns a static string.
const char* toString(LicenseState state) noexcept;

} // namespace afterglow
