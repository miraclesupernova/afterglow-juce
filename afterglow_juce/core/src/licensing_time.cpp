/// @file licensing_time.cpp
/// What time does to the licence in hand: the clock guard, expiry, and the planned call.
#include "afterglow/clock_guard.hpp"
#include "afterglow/licensing.hpp"
#include "licensing_events.hpp"

#include <algorithm>
#include <utility>

namespace afterglow {

namespace {
/// How often the clock guard's advancing mark is saved.
constexpr std::int64_t kSaveMarkSeconds = 60 * 60;
} // namespace

void Licensing::keepPace(std::int64_t nowMs) {
    const std::int64_t floor = paceFloor(pace_, ports_.clock.nowUnixSeconds(), nowMs);
    if (floor > 0) {
        highWater_ = std::max(highWater_, floor - skew_); // the mark is in server time
    }
}

void Licensing::foldStamp() {
    const auto stamp = ports_.storage.changedAtUnix();
    if (!stamp || skewMeasured_) {
        return; // a live answer measured this clock: the skew corrects it from then on
    }
    // As a mark it trips the guard only once this clock is kMaxStampSkewSeconds behind it.
    highWater_ = std::max(highWater_, *stamp - kMaxStampSkewSeconds + kMaxClockSkewSeconds);
}

void Licensing::checkTime(std::int64_t nowMs, Outcome& out) {
    keepPace(nowMs);
    const std::int64_t now = serverNow();
    if (checkClock(now, highWater_, detail::guardedIat(claims_)) == ClockCheck::RolledBack) {
        // A mark that trips is saved at once (once), so the next launch on this clock is caught
        // before any audio plays.
        if (checkClock(now, highWater_, 0) == ClockCheck::RolledBack &&
            checkClock(now, savedHighWater_, 0) == ClockCheck::Ok && !token_.empty()) {
            persist(false);
        }
        clockRolledBack(allowsNewSession(snapshot_), nowMs, out);
        return;
    }
    highWater_ = advanceHighWater(highWater_, now);
    if (highWater_ - savedHighWater_ >= kSaveMarkSeconds && !token_.empty()) {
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

void Licensing::recheck(std::int64_t nowMs, Outcome& out) {
    if (!allowsNewSession(snapshot_) || nowMs < recheckAtMs_) {
        return;
    }
    if (snapshot_.state == LicenseState::Trial && claims_ && !detail::isValid(*claims_)) {
        return; // a denial that leaves a trial running until its next launch (license_state.cpp)
    }
    recheckAtMs_ = nowMs + kRecheckMs;
    auto proof = verifyStored(token_, licenseId_);
    if (proof && detail::isValid(*proof)) {
        if (proof->offline && claims_) {
            // The server's later word on an offline file's licence (keepsOfflineFile()).
            proof->validatedAt = std::max(proof->validatedAt, claims_->validatedAt);
        }
        claims_ = std::move(proof); // what is in memory is what was signed
        return;
    }
    // An ordinary end, as the state machine knows it: a session that plays keeps its audio.
    apply(snapshot_.state == LicenseState::FloatingLeased ? EventKind::LeaseRenewFailed
                                                          : EventKind::Expired,
          nowMs, out);
    confirmNow_ = true; // the server settles it: a fresh answer restores a licence that is good
}

bool Licensing::wouldPlay(const Claims& claims) const noexcept {
    return detail::isValid(claims) && highWater_ < claims.exp;
}

void Licensing::clockRolledBack(bool blame, std::int64_t nowMs, Outcome& out) {
    apply(EventKind::ClockRolledBack, nowMs, out);
    clockBehind_ = clockBehind_ || (blame && snapshot_.state == LicenseState::Expired);
    confirmNow_ = true; // only a fresh answer restores trust, once the clock is right
}

void Licensing::scheduledCall(std::int64_t nowMs, Outcome& out) {
    const Plan p = plan(scheduleInput());
    if (p.call != Call::None && serverNow() >= p.atUnix) {
        call(p.call == Call::Validate, nowMs, out);
    }
}

Outcome Licensing::check(std::int64_t nowMs) {
    Outcome out;
    out.transition.next = snapshot_;
    if (loadOwed_) {
        loadAgain(nowMs, out); // the customer asks: now, not at the next tick
        out.kind = Outcome::Kind::Idle;
        out.code.clear();
    }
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
    const std::int64_t local = ports_.clock.nowUnixSeconds();
    const Answer a = validate ? client_->validate(licenseId_, credential_, local)
                              : client_->lease(licenseId_, credential_, local);
    const std::int64_t now = serverNow();
    answer(validate ? Op::Validate : Op::Lease, a, local, nowMs, out);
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
    in.keyWanted = keyWanted_;
    in.validatedAt = claims_ ? claims_->validatedAt : 0;
    in.leaseUntil = claims_ ? claims_->leaseUntil : 0;
    in.failures = failures_;
    in.lastFailureAt = lastFailureAt_;
    return in;
}

std::int64_t Licensing::nextTickUnix() const noexcept {
    // The plan and the token are in server time; the caller sleeps on this machine's clock.
    const auto local = [this](std::int64_t serverTime) {
        return serverTime == kNever ? kNever : serverTime + skew_;
    };
    std::int64_t at = local(plan(scheduleInput()).atUnix);
    if (claims_ && detail::isValid(*claims_) && allowsNewSession(snapshot_)) {
        at = std::min(at, local(claims_->exp));
    }
    if (grant_) {
        at = std::min(at, grant_->nextPollAt);
    }
    return at;
}

} // namespace afterglow
