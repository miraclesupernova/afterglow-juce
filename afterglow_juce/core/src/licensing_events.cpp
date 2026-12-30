/// @file licensing_events.cpp
/// Result codes to events, and answers to outcomes.
#include "licensing_events.hpp"

namespace afterglow::detail {

bool isValid(const Claims& c) noexcept {
    return c.valid && c.code == "VALID";
}

Event eventFor(const Claims& c, bool newSeat, bool fresh, std::int64_t nowMs) noexcept {
    Event e;
    e.fresh = fresh;
    e.nowMs = nowMs;
    e.floating = c.leaseUntil != 0;
    if (isValid(c)) {
        e.kind = c.trial      ? EventKind::TrialStarted
                 : newSeat    ? EventKind::Activated
                 : e.floating ? EventKind::LeaseAcquired
                              : EventKind::Validated;
        return e;
    }
    if (c.code == "EXPIRED") {
        e.kind = EventKind::Expired;
    } else if (c.code == "REVOKED" || c.code == "SUSPENDED") {
        e.kind = EventKind::Revoked;
    } else if (c.code == "NOT_FOUND") {
        e.kind = EventKind::NotFound;
    } else if (c.code == "NO_SEATS_AVAILABLE") {
        e.kind = EventKind::LeaseRenewFailed;
    } else {
        e.kind = EventKind::NotActivated; // NOT_ACTIVATED, TOO_MANY_ACTIVATIONS, unknown
    }
    return e;
}

bool leavesTrial(const Claims& c) noexcept {
    return !isValid(c) && eventFor(c, false, false, 0).kind == EventKind::NotActivated;
}

void describe(const Answer& a, Outcome& out) {
    switch (a.kind) {
    case Answer::Kind::Done:
    case Answer::Kind::Token:
        out.kind = Outcome::Kind::Ok;
        break;
    case Answer::Kind::Refused:
        out.kind = Outcome::Kind::Refused;
        out.code = a.errorCode;
        out.resetsAtUnix = a.resetsAtUnix;
        break;
    case Answer::Kind::NoEntropy:
        out.kind = Outcome::Kind::Failed;
        out.code = "NO_ENTROPY";
        break;
    case Answer::Kind::Unreachable:
        out.kind = Outcome::Kind::Unreachable;
        out.code = a.errorCode; // why, when the server said (RATE_LIMITED, INVALID_API_KEY)
        break;
    case Answer::Kind::Waiting:
        out.kind = Outcome::Kind::Waiting;
        out.code = a.errorCode;
        break;
    }
}

bool later(const Claims& a, const Claims& b) noexcept {
    if (a.validatedAt != b.validatedAt) {
        return a.validatedAt > b.validatedAt;
    }
    return isValid(a) && isValid(b) && a.leaseUntil > b.leaseUntil;
}

} // namespace afterglow::detail
