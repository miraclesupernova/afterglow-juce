/// @file licensing_seat.cpp
/// Giving a seat back: a floating one on purpose or as the host closes, and the device's own.
#include "afterglow/licensing.hpp"
#include "licensing_events.hpp"

namespace afterglow {
namespace {

/// Within this of its end, a borrow given back is free on the server at once: the server's
/// margin, the default lease length.
constexpr std::int64_t kBorrowMarginSeconds = 15 * 60;

} // namespace

bool Licensing::syncSeat(std::int64_t nowMs, Outcome& out) {
    sync(nowMs, out);
    if (!licenseId_.empty() && floating_) {
        return true;
    }
    out.kind = Outcome::Kind::Failed;
    out.code = std::string(outcome::kNoLicense);
    return false;
}

Outcome Licensing::release(std::int64_t nowMs) {
    if (!client_ || licenseId_.empty() || !floating_) {
        Outcome none;
        none.kind = Outcome::Kind::Failed;
        none.code = std::string(outcome::kNoLicense);
        return none;
    }
    Outcome out;
    out.transition.next = snapshot_;
    if (!syncSeat(nowMs, out)) {
        return out;
    }
    const auto a = client_->release(licenseId_, credential_);
    detail::describe(a, out);
    // The server no longer knows this credential: the seller removed this computer, or it
    // was activated again elsewhere. There is no seat of ours left to give back, which is
    // what the customer asked for; taking one again says what became of the activation.
    const bool notOurs =
        a.kind == Answer::Kind::Refused && a.errorCode == "DEVICE_CREDENTIAL_INVALID";
    if (notOurs) {
        out.kind = Outcome::Kind::Ok;
        out.code.clear();
    }
    if (a.kind == Answer::Kind::Done || notOurs) {
        // The token in hand still verifies until it expires, so it goes, here and in the file:
        // no format plays on it. An ordinary lease is free on the server now. A borrow is not:
        // the server counts it until its end, unless that is within its margin, and the file
        // keeps that end so every format can say so.
        released_ = true;
        failures_ = 0;
        if (!notOurs && borrowedUntil_ - serverNow() > kBorrowMarginSeconds) {
            out.seatFreesAtUnix = borrowedUntil_;
        } else {
            borrowedUntil_ = 0;
        }
        token_.clear();
        claims_.reset();
        const bool saved = persist(Write::Merge);
        apply(EventKind::LeaseRenewFailed, nowMs, out);
        out.transition.showNotice = false; // given back on purpose, not lost
        if (!saved) {
            // The server freed the seat, but the file still holds its token: another format,
            // or the next launch, would play on it. Say so, so the customer can fix the folder.
            out.kind = Outcome::Kind::Failed;
            out.code = std::string(outcome::kNotSaved);
            saveOwed_ = !unsaved_; // and a later tick writes it
            keepUnsaved();
        }
    }
    return out;
}

Outcome Licensing::releaseOnClose(std::int64_t nowMs) {
    Outcome out;
    out.transition.next = snapshot_;
    if (!client_) {
        return out;
    }
    lockWaitMs_ = kClosingLockTimeoutMs; // the host waits for this
    // Another format may have borrowed the seat, given it back or deactivated since this one's
    // last tick: the file says so, and its word decides. (A read needs no lock: writes replace
    // the file whole. sync() takes the lock itself if it has to write.)
    sync(nowMs, out);
    if (licenseId_.empty() || !floating_ || released_ || borrowed()) {
        return out;
    }
    // The file keeps its token: the lease's own end bounds it, as a crashed plugin's does. The
    // file is not marked given back, or every format would wait for the customer to ask.
    detail::describe(client_->release(licenseId_, credential_), out);
    return out;
}

Outcome Licensing::deactivate(std::int64_t nowMs) {
    if (!client_) {
        Outcome none;
        none.kind = Outcome::Kind::Failed;
        none.code = std::string(outcome::kNoLicense);
        return none;
    }
    Outcome out;
    out.transition.next = snapshot_;
    sync(nowMs, out); // free the seat the file holds now, not one another format replaced
    if (licenseId_.empty()) {
        out.kind = Outcome::Kind::Failed;
        out.code = std::string(outcome::kNoLicense);
        return out;
    }
    const auto a = client_->deactivate(licenseId_, credential_);
    detail::describe(a, out);
    bool stillHeld = false;
    if (a.kind == Answer::Kind::Refused && a.errorCode == "DEVICE_CREDENTIAL_INVALID") {
        // Three things end a credential: a deactivation whose answer never came, the seller
        // removing this computer, and another activation of it, whose seat this didn't free.
        // The server tells them apart: does this computer hold a seat of the licence? Nothing
        // has to be remembered for it, so a retry after a restart is judged alike.
        const auto asked =
            client_->validate(licenseId_, credential_, ports_.clock.nowUnixSeconds());
        if (asked.kind != Answer::Kind::Token) {
            detail::describe(asked, out);
            return out; // can't be told now: the licence stays, to be removed again
        }
        // These two judge a seat that is held; a computer without one is NOT_ACTIVATED.
        stillHeld = detail::isValid(asked.claims) || asked.claims.code == "TOO_MANY_ACTIVATIONS" ||
                    asked.claims.code == "NO_SEATS_AVAILABLE";
    } else if (a.kind != Answer::Kind::Done) {
        return out;
    }
    const std::string credential = credential_;
    const bool removed = removeFile(credential);
    forget();
    out.kind = Outcome::Kind::Ok;
    out.code.clear();
    if (!removed) {
        // The seat is free, but the next launch would play on the file until its token ends.
        removeOwed_ = credential;
        out.kind = Outcome::Kind::Failed;
        out.code = std::string(outcome::kNotSaved);
    }
    if (stillHeld) { // said before a file left behind, which tick() goes on removing
        out.kind = Outcome::Kind::Failed;
        out.code = std::string(outcome::kSeatStillHeld);
    }
    apply(EventKind::Deactivated, nowMs, out);
    return out;
}

} // namespace afterglow
