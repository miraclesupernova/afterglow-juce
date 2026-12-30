// Per-instance session latches. Audio-thread code: no allocation, no locks, no throws.
#include "afterglow/license_state.hpp"

#include <algorithm>

namespace afterglow {
namespace {

using S = LicenseState;

/// A session on a floating lease tracks when it lost the lease (whatever the state became:
/// lease lost, revoked, expired). It forgets it when a lease is held again, and is no longer on
/// one at all once a licence without seats plays: a later denial of that never mutes it.
Session trackLease(Session session, const Snapshot& snapshot, std::int64_t nowMs) noexcept {
    if (!session.onLease) {
        return session;
    }
    if (allowsNewSession(snapshot)) {
        session.onLease = snapshot.state == S::FloatingLeased;
        session.leaseLost = false;
    } else if (!session.leaseLost) {
        session.leaseLost = true;
        session.leaseLostAtMs =
            snapshot.state == S::FloatingLeaseLost ? snapshot.leaseLostAtMs : nowMs;
    } else if (snapshot.state == S::FloatingLeaseLost) {
        // Held again and lost again while no block ran: the time counts from the last loss.
        session.leaseLostAtMs = std::max(session.leaseLostAtMs, snapshot.leaseLostAtMs);
    }
    return session;
}

Session resolve(const Session& pending, const Snapshot& snapshot) noexcept {
    Session out = pending;
    out.resolved = true;
    out.audioAllowed = allowsNewSession(snapshot);
    out.onLease = out.audioAllowed && snapshot.state == S::FloatingLeased;
    return out;
}

} // namespace

Session startSession(const Snapshot& snapshot) noexcept {
    Session pending;
    if (snapshot.state == S::Loading) {
        pending.audioAllowed = true; // pass audio until the cache is read
        return pending;
    }
    return resolve(pending, snapshot);
}

Session refreshSession(const Session& session, const Snapshot& snapshot,
                       const SessionInput& input) noexcept {
    if (!session.resolved) {
        if (snapshot.state != S::Loading) {
            return resolve(session, snapshot); // the one decision a pending session gets
        }
        if (!session.pendingTimed) {
            Session timed = session; // the first block starts the timer
            timed.pendingTimed = true;
            timed.pendingSinceMs = input.nowMs;
            return timed;
        }
        if (input.nowMs - session.pendingSinceMs < kMaxPendingMs) {
            return session;
        }
        Session timedOut = session; // the load never finished: no free licence
        timedOut.resolved = true;
        timedOut.audioAllowed = false;
        return timedOut;
    }
    Session out = trackLease(session, snapshot, input.nowMs);
    if (allowsNewSession(snapshot)) {
        out.onLease = out.audioAllowed ? out.onLease : snapshot.state == S::FloatingLeased;
        out.audioAllowed = true;
        return out;
    }
    const bool capped = out.leaseLost && input.nowMs - out.leaseLostAtMs >= kLostLeaseCapMs;
    if (capped && !input.transportPlaying) {
        out.audioAllowed = false; // at rest, never mid-playback
    }
    return out;
}

bool sessionAudioEnabled(const Session& session) noexcept {
    return session.audioAllowed;
}

} // namespace afterglow
