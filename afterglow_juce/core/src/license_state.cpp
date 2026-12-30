// The licensing state machine. Each event has one small handler; apply() dispatches.
#include "afterglow/license_state.hpp"

namespace afterglow {
namespace {

using S = LicenseState;

Transition stay(const Snapshot& current) noexcept {
    return Transition{current, false, false};
}

/// Moves to next. A notice is shown only on an actual change, so a repeated
/// Expired or Revoked reply does not re-raise the same notice on every check.
Transition moveTo(const Snapshot& current, LicenseState next, bool notice = false) noexcept {
    Snapshot out = current;
    out.state = next;
    if (next == S::FloatingLeased) {
        out.leaseLostAtMs = 0; // held: the next loss is a new one
    }
    const bool changed = next != current.state;
    return Transition{out, changed, notice && changed};
}

/// A token read back from the licence file only resolves Loading. Anything else (lifting a
/// revocation, an expiry or a grace period) needs a fresh server reply, so a stale cached
/// token can never undo a denial the server sent later.
bool tokenMayMove(const Snapshot& current, const Event& event) noexcept {
    return event.fresh || current.state == S::Loading;
}

Transition onActivated(const Snapshot& current, const Event& event) noexcept {
    if (!tokenMayMove(current, event)) {
        return stay(current);
    }
    return moveTo(current, event.floating ? S::FloatingLeased : S::Licensed);
}

/// The licence in hand is neither a trial nor floating, or its answer would be TrialStarted or
/// LeaseAcquired. So a fresh one leaves every state: another plugin format may have brought it
/// here through the shared licence file, over a trial or a floating licence too.
Transition onValidated(const Snapshot& current, const Event& event) noexcept {
    return tokenMayMove(current, event) ? moveTo(current, S::Licensed) : stay(current);
}

/// A fresh lease also leaves Revoked: a suspended licence that was reinstated can lease again
/// without a restart.
Transition onLeaseAcquired(const Snapshot& current, const Event& event) noexcept {
    if (!event.floating || !tokenMayMove(current, event)) {
        return stay(current);
    }
    return moveTo(current, S::FloatingLeased);
}

/// From Loading too: a floating licence whose stored lease has ended starts without a seat.
/// The server's own fresh word (NO_SEATS_AVAILABLE) leaves every state: the licence itself is
/// good again, or it would have been refused as one, and only a seat is missing. A lease that
/// ran out here, or a call that failed, says nothing of a denial.
Transition onLeaseRenewFailed(const Snapshot& current, const Event& event) noexcept {
    const bool held = current.state == S::FloatingLeased || current.state == S::Loading;
    if (current.state == S::FloatingLeaseLost || (!held && !event.fresh)) {
        return stay(current);
    }
    Transition t = moveTo(current, S::FloatingLeaseLost, true);
    if (t.next.leaseLostAtMs == 0) { // else no seat was held since: still the same loss
        t.next.leaseLostAtMs = event.nowMs;
    }
    return t;
}

/// The server says this device holds no seat: a copied licence file stops here. A trial in use
/// stays: Licensing ends it at the trial's own end (trial.hpp).
Transition onNotActivated(const Snapshot& current, const Event& event) noexcept {
    switch (current.state) {
    case S::Loading:
    case S::Licensed:
    case S::GracePeriod:
    case S::Expired:
        return moveTo(current, S::Unlicensed, true);
    case S::FloatingLeased:
        return onLeaseRenewFailed(current, event);
    case S::Unlicensed:
    case S::Trial:
    case S::Revoked:
    case S::FloatingLeaseLost:
        return stay(current);
    }
    return stay(current);
}

/// A trial token. A fresh one also lifts an ended or revoked trial the seller extended or
/// reinstated, and replaces a licence that is no longer held here (the server answers TRIAL_USED
/// to a computer that holds one): a trial must never play on as the full product.
Transition onTrialStarted(const Snapshot& current, const Event& event) noexcept {
    switch (current.state) {
    case S::Loading:
    case S::Licensed:
    case S::GracePeriod:
    case S::FloatingLeased:
        return moveTo(current, S::Trial); // plays already: only as what it now is
    case S::Unlicensed:
    case S::Trial:
    case S::Expired:
    case S::Revoked:
    case S::FloatingLeaseLost:
        return event.fresh ? moveTo(current, S::Trial) : stay(current);
    }
    return stay(current);
}

/// The clock was set back: nothing that trusts the local clock offline stands.
Transition onClockRolledBack(const Snapshot& current) noexcept {
    switch (current.state) {
    case S::Unlicensed:
    case S::Expired:
    case S::Revoked:
        return stay(current);
    case S::Loading:
    case S::Trial:
    case S::Licensed:
    case S::GracePeriod:
    case S::FloatingLeased:
    case S::FloatingLeaseLost:
        return moveTo(current, S::Expired, true);
    }
    return moveTo(current, S::Expired, true);
}

} // namespace

Transition apply(const Snapshot& current, const Event& event) noexcept {
    const S state = current.state;
    switch (event.kind) {
    case EventKind::CacheEmpty:
        return state == S::Loading ? moveTo(current, S::Unlicensed) : stay(current);
    case EventKind::LoadFailed:
        return state == S::Loading ? moveTo(current, S::Unlicensed, true) : stay(current);
    case EventKind::TrialStarted:
        return onTrialStarted(current, event);
    case EventKind::Activated:
        return onActivated(current, event);
    case EventKind::Validated:
        return onValidated(current, event);
    case EventKind::ValidationFailed:
        return stay(current); // RefreshDue and GraceExpired drive the consequences.
    case EventKind::RefreshDue:
        return state == S::Licensed ? moveTo(current, S::GracePeriod, true) : stay(current);
    case EventKind::GraceExpired:
        return state == S::GracePeriod ? moveTo(current, S::Expired, true) : stay(current);
    case EventKind::Expired:
        return state == S::Revoked ? stay(current) : moveTo(current, S::Expired, true);
    case EventKind::Revoked:
        return moveTo(current, S::Revoked, true);
    case EventKind::LeaseAcquired:
        return onLeaseAcquired(current, event);
    case EventKind::LeaseRenewFailed:
        return onLeaseRenewFailed(current, event);
    case EventKind::Deactivated:
        return moveTo(current, S::Unlicensed);
    case EventKind::NotActivated:
        return onNotActivated(current, event);
    case EventKind::NotFound:
        return moveTo(current, S::Unlicensed, true);
    case EventKind::ClockRolledBack:
        return onClockRolledBack(current);
    }
    return stay(current);
}

bool allowsNewSession(const Snapshot& snapshot) noexcept {
    switch (snapshot.state) {
    case S::Trial:
    case S::Licensed:
    case S::GracePeriod:
    case S::FloatingLeased:
        return true;
    case S::Loading: // pending sessions are handled by startSession/refreshSession
    case S::Unlicensed:
    case S::Expired:
    case S::Revoked:
    case S::FloatingLeaseLost: // the seat went to someone else: new sessions wait for a lease
        return false;
    }
    return false;
}

const char* toString(LicenseState state) noexcept {
    switch (state) {
    case S::Loading:
        return "Loading";
    case S::Unlicensed:
        return "Unlicensed";
    case S::Trial:
        return "Trial";
    case S::Licensed:
        return "Licensed";
    case S::GracePeriod:
        return "GracePeriod";
    case S::Expired:
        return "Expired";
    case S::Revoked:
        return "Revoked";
    case S::FloatingLeased:
        return "FloatingLeased";
    case S::FloatingLeaseLost:
        return "FloatingLeaseLost";
    }
    return "Unknown";
}

} // namespace afterglow
