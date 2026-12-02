/// @file licensing_events.cpp
/// Result codes to events.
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

} // namespace afterglow::detail
