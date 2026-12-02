/// @file licensing_time.cpp
/// What time does to the licence in hand: the clock guard, expiry, and the planned call.
#include "afterglow/clock_guard.hpp"
#include "afterglow/licensing.hpp"
#include "licensing_events.hpp"

#include <algorithm>

namespace afterglow {

namespace {
/// How often the clock guard's advancing mark is saved.
constexpr std::int64_t kSaveMarkSeconds = 60 * 60;
} // namespace

void Licensing::checkTime(std::int64_t nowMs, Outcome& out) {
    const std::int64_t now = ports_.clock.nowUnixSeconds();
    if (checkClock(now, highWater_, detail::guardedIat(claims_)) == ClockCheck::RolledBack) {
        apply(EventKind::ClockRolledBack, nowMs, out);
        confirmNow_ = true; // only a fresh answer restores trust, once the clock is right
        return;
    }
    highWater_ = advanceHighWater(highWater_, now);
    if (now - savedHighWaterAt_ >= kSaveMarkSeconds && !token_.empty()) {
        persist(false);
    }
    if (!claims_ || !detail::isValid(*claims_) || !allowsNewSession(snapshot_) ||
        now < claims_->exp) {
        return;
    }
    apply(floating_                                      ? EventKind::LeaseRenewFailed
          : snapshot_.state == LicenseState::GracePeriod ? EventKind::GraceExpired
                                                         : EventKind::Expired,
          nowMs, out);
}

void Licensing::scheduledCall(std::int64_t nowMs, Outcome& out) {
    const Plan p = plan(scheduleInput());
    if (p.call != Call::None && ports_.clock.nowUnixSeconds() >= p.atUnix) {
        call(p.call == Call::Validate, nowMs, out);
    }
}

Outcome Licensing::check(std::int64_t nowMs) {
    Outcome out;
    out.transition.next = snapshot_;
    if (!client_ || licenseId_.empty() || credential_.empty()) {
        out.kind = Outcome::Kind::Failed;
        out.code = std::string(outcome::kNoLicense);
        return out;
    }
    sync(nowMs, out);
    if (licenseId_.empty()) {
        return out; // another format deactivated this device meanwhile
    }
    released_ = false;
    call(!floating_, nowMs, out);
    return out;
}

void Licensing::call(bool validate, std::int64_t nowMs, Outcome& out) {
    const std::int64_t now = ports_.clock.nowUnixSeconds();
    const Answer a = validate ? client_->validate(licenseId_, credential_, now)
                              : client_->lease(licenseId_, credential_, now);
    answer(validate ? Op::Validate : Op::Lease, a, nowMs, out);
    if (a.kind == Answer::Kind::Token) {
        return;
    }
    if (validate) {
        apply(EventKind::ValidationFailed, nowMs, out);
        // No grace period for an offline file: its signed end is the deadline, and an
        // air-gapped machine is never expected to get through.
        if (claims_ && !claims_->offline && now >= claims_->validatedAt + kRefreshSeconds) {
            apply(EventKind::RefreshDue, nowMs, out);
        }
    } else if (snapshot_.state == LicenseState::Loading ||
               (claims_ && now >= claims_->leaseUntil)) {
        apply(EventKind::LeaseRenewFailed, nowMs, out); // no seat to start on, or it ran out
    }
}

ScheduleInput Licensing::scheduleInput() const noexcept {
    ScheduleInput in;
    in.state = snapshot_.state;
    in.haveLicense = !licenseId_.empty() && !credential_.empty();
    in.floating = floating_;
    in.released = released_;
    in.confirmNow = confirmNow_;
    in.validatedAt = claims_ ? claims_->validatedAt : 0;
    in.leaseUntil = claims_ ? claims_->leaseUntil : 0;
    in.failures = failures_;
    in.lastFailureAt = lastFailureAt_;
    return in;
}

std::int64_t Licensing::nextTickUnix() const noexcept {
    std::int64_t at = plan(scheduleInput()).atUnix;
    if (claims_ && detail::isValid(*claims_) && allowsNewSession(snapshot_)) {
        at = std::min(at, claims_->exp);
    }
    if (grant_) {
        at = std::min(at, grant_->nextPollAt);
    }
    return at;
}

} // namespace afterglow
