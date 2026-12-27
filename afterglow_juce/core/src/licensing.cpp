/// @file licensing.cpp
/// The calls a plugin makes, and what their answers do to the licence in hand.
#include "afterglow/licensing.hpp"

#include "afterglow/feedback.hpp"
#include "api_wire.hpp"
#include "licensing_events.hpp"

#include <algorithm>
#include <utility>

namespace afterglow {
namespace {

/// Within this of its end, a borrow given back is free on the server at once: the server's
/// margin, the default lease length.
constexpr std::int64_t kBorrowMarginSeconds = 15 * 60;

Outcome failed(std::string_view code) {
    Outcome out;
    out.kind = Outcome::Kind::Failed;
    out.code = std::string(code);
    return out;
}

/// Why there is no API client: the build's configuration, or else the machine's ID.
std::string_view noClient(const ApiConfig& config) {
    return validConfig(config) ? outcome::kNoDeviceId : outcome::kBadConfig;
}

/// A signed refusal of a seat's request, not of the licence: a borrow the policy doesn't allow,
/// or a floating seat of a licence that has none.
bool refusesRequestOnly(const Claims& c) {
    return !detail::isValid(c) &&
           (c.code == "BORROWING_NOT_ALLOWED" || c.code == "LICENSE_NOT_FLOATING");
}

/// An answer without a token, as an Outcome.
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

} // namespace

Licensing::Licensing(ApiConfig config, LicensingPorts ports)
    : config_(std::move(config)), ports_(ports) {}

bool Licensing::borrowed() const noexcept {
    return floating_ && !released_ && borrowedUntil_ > serverNow();
}

std::int64_t Licensing::borrowHeldUntil() const noexcept {
    return floating_ && borrowedUntil_ > serverNow() ? borrowedUntil_ : 0;
}

std::int64_t Licensing::serverNow() const noexcept {
    return ports_.clock.nowUnixSeconds() - skew_;
}

void Licensing::apply(const Event& event, Outcome& out) {
    const Transition t = afterglow::apply(snapshot_, event);
    snapshot_ = t.next;
    out.transition.next = t.next;
    out.transition.changed = out.transition.changed || t.changed;
    out.transition.showNotice = out.transition.showNotice || t.showNotice;
}

void Licensing::apply(EventKind kind, std::int64_t nowMs, Outcome& out) {
    Event e;
    e.kind = kind;
    e.nowMs = nowMs;
    apply(e, out);
}

void Licensing::noteBuildRefusal(const std::string& code, Outcome& out) {
    if (!wire::refusesBuild(code)) {
        return;
    }
    // Said once, when it starts: the licence in hand runs on as offline, and its owner would
    // otherwise first hear of it when the token ends.
    if (serviceProblem_.empty() && !licenseId_.empty()) {
        out.transition.showNotice = true;
    }
    serviceProblem_ = code;
}

bool Licensing::keepsOfflineFile(Op op, const Claims& fresh) const noexcept {
    return op == Op::Validate && detail::isValid(fresh) && claims_ && claims_->offline &&
           detail::isValid(*claims_) && claims_->sub == fresh.sub && claims_->exp > fresh.exp;
}

void Licensing::answer(Op op, const Answer& a, std::int64_t sentAt, std::int64_t nowMs,
                       Outcome& out) {
    const bool newSeat = op == Op::Activate || op == Op::Trial;
    if (a.kind != Answer::Kind::Token) {
        describe(a, out);
        if (a.kind == Answer::Kind::Unreachable) {
            noteBuildRefusal(a.errorCode, out);
        }
        if (!newSeat) {
            ++failures_;
            lastFailureAt_ = serverNow();
        }
        return;
    }
    serviceProblem_.clear(); // the server answers this build
    const bool valid = detail::isValid(a.claims);
    out.kind = valid ? Outcome::Kind::Ok : Outcome::Kind::Denied;
    out.code = a.claims.code;
    if (newSeat && !valid) {
        return; // a wrong serial or a used trial leaves the licence in hand alone
    }
    if ((op == Op::Lease || op == Op::Borrow) && refusesRequestOnly(a.claims)) {
        out.kind = Outcome::Kind::Refused; // the licence in hand stays as it is
        ++failures_;
        lastFailureAt_ = serverNow();
        return;
    }
    // A live answer was signed after the request left: this clock then, less its iat, is the
    // skew. Measured from when it arrived instead, an answer held on the way for days would
    // set the clock back by as much. An offline file's machine never reaches the server, so
    // only its own clock counts.
    skew_ = a.claims.offline ? 0 : sentAt - a.claims.iat;
    skewMeasured_ = skewMeasured_ || !a.claims.offline;
    pace_.reset(); // the mark starts again from this answer
    failures_ = valid ? 0 : failures_ + 1;
    lastFailureAt_ = valid ? 0 : serverNow();
    if (newSeat) {
        licenseId_ = a.claims.sub;
        credential_ = a.credential;
        floating_ = a.claims.leaseUntil != 0;
        released_ = false;
        borrowedUntil_ = 0;
        contentClaim_.clear(); // sealed to the seat it came with
        loadOwed_ = false;     // this seat's file replaces whatever is there
        removeOwed_.clear();
    }
    if (!a.claims.contentKeys.empty()) {
        contentClaim_ = a.claims.contentKeys; // an answer without them takes none away
    }
    if (keepsOfflineFile(op, a.claims)) {
        // The customer carries the file's token to play offline until its end; the server's
        // ordinary answer lasts only the offline grace. Its word is taken (the schedule moves
        // on from it), its token is not. A denial replaces the file's token below.
        claims_->validatedAt = a.claims.validatedAt;
    } else {
        token_ = a.token;
        claims_ = a.claims;
    }
    confirmNow_ = false;
    clockBehind_ = false; // the server's word, judged on its clock
    // Server time forgives a clock that once ran fast. An offline file's machine never syncs
    // its clock, so its mark starts from that clock instead.
    highWater_ = a.claims.offline ? ports_.clock.nowUnixSeconds() : a.claims.iat;
    if (op == Op::Borrow && valid) {
        borrowedUntil_ = a.claims.leaseUntil;
        released_ = false; // taken again, even after release(): the file must not say given back
    }
    savedClockBehind_ =
        -skew_ > kMaxClockSkewSeconds && -skew_ <= kMaxSavedClockBehindSeconds ? -skew_ : 0;
    const bool saved = persist(newSeat);
    if (newSeat) {
        unsaved_ = !saved; // the seat is taken either way; tick() writes it later
        if (!saved) {
            keepUnsaved();
            out.code = std::string(outcome::kNotSaved);
        }
    } else if (!saved && !unsaved_ && valid && (op == Op::Lease || op == Op::Borrow)) {
        // The file still says what came before, given back perhaps, or knows no borrow: the
        // seat the server has just given is written by a later tick, not dropped for it.
        saveOwed_ = true;
        keepUnsaved();
    }
    apply(detail::eventFor(a.claims, newSeat, true, nowMs), out);
}

Outcome Licensing::activate(std::string_view serial, std::int64_t nowMs) {
    if (!ensureClient()) {
        return failed(noClient(config_));
    }
    Outcome out;
    out.transition.next = snapshot_;
    if (characterCount(serial) > kMaxSerialCharacters) {
        // The server reads no serial this long: it would refuse the request as a whole, with
        // a code that says nothing of the serial. Said here as what it is, nothing sent.
        out.kind = Outcome::Kind::Refused;
        out.code = "SERIAL_MALFORMED";
        return out;
    }
    const auto sent = ports_.clock.nowUnixSeconds();
    answer(Op::Activate, client_->activate(serial, sent), sent, nowMs, out);
    return out;
}

Outcome Licensing::migrate(std::string_view license, std::int64_t nowMs) {
    if (license.empty() || license.size() > kMaxLegacyLicenseBytes) {
        return failed(outcome::kLegacySize);
    }
    if (!ensureClient()) {
        return failed(noClient(config_));
    }
    Outcome out;
    out.transition.next = snapshot_;
    const auto sent = ports_.clock.nowUnixSeconds();
    answer(Op::Activate, client_->migrate(license, sent), sent, nowMs, out);
    return out;
}

Outcome Licensing::startTrial(std::string_view email, std::int64_t nowMs,
                              const TrialOptions& options) {
    if (!ensureClient()) {
        return failed(noClient(config_));
    }
    Outcome out;
    out.transition.next = snapshot_;
    // As the server reads it: the space a paste or a keyboard's suggestion adds is no typo.
    constexpr std::string_view kSpace = " \t\r\n\v\f";
    email.remove_prefix(std::min(email.find_first_not_of(kSpace), email.size()));
    email = email.substr(0, email.find_last_not_of(kSpace) + 1);
    if (!email.empty() && !looksLikeEmail(email)) {
        // A typo the server would refuse too (EMAIL_INVALID): said at once, nothing sent. The
        // server still decides about every address that is sent.
        out.kind = Outcome::Kind::Refused;
        out.code = "EMAIL_INVALID";
        return out;
    }
    const auto sent = ports_.clock.nowUnixSeconds();
    answer(Op::Trial, client_->startTrial(email, sent, options), sent, nowMs, out);
    return out;
}

Outcome Licensing::lease(std::int64_t nowMs) {
    if (!client_ || licenseId_.empty() || !floating_) {
        return failed(outcome::kNoLicense);
    }
    released_ = false;
    Outcome out;
    out.transition.next = snapshot_;
    const auto sent = ports_.clock.nowUnixSeconds();
    answer(Op::Lease, client_->lease(licenseId_, credential_, sent), sent, nowMs, out);
    return out;
}

Outcome Licensing::borrow(std::int64_t seconds, std::int64_t nowMs) {
    if (!client_ || licenseId_.empty() || !floating_) {
        return failed(outcome::kNoLicense);
    }
    Outcome out;
    out.transition.next = snapshot_;
    const auto now = ports_.clock.nowUnixSeconds();
    answer(Op::Borrow, client_->borrow(licenseId_, credential_, seconds, now), now, nowMs, out);
    return out;
}

Outcome Licensing::release(std::int64_t nowMs) {
    if (!client_ || licenseId_.empty() || !floating_) {
        return failed(outcome::kNoLicense);
    }
    Outcome out;
    out.transition.next = snapshot_;
    const auto a = client_->release(licenseId_, credential_);
    describe(a, out);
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
        const bool saved = persist(false);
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
    describe(client_->release(licenseId_, credential_), out);
    return out;
}

Outcome Licensing::deactivate(std::int64_t nowMs) {
    if (!client_) {
        return failed(outcome::kNoLicense);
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
    describe(a, out);
    // The API answers a repeat of a deactivation that succeeded with this code.
    if (a.kind != Answer::Kind::Done &&
        !(a.kind == Answer::Kind::Refused && a.errorCode == "DEVICE_CREDENTIAL_INVALID")) {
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
    apply(EventKind::Deactivated, nowMs, out);
    return out;
}

Outcome Licensing::tick(std::int64_t nowMs) {
    Outcome out;
    out.transition.next = snapshot_;
    if (grant_ && client_ && ports_.clock.nowUnixSeconds() >= grant_->nextPollAt) { // local
        return pollGrant(nowMs); // activation by account: its own tick
    }
    if (loadOwed_) {
        loadAgain(nowMs, out);
    }
    if (!client_ || (snapshot_.state == LicenseState::Loading && !floating_)) {
        return out; // load() first
    }
    sync(nowMs, out);
    checkTime(nowMs, out);
    recheck(nowMs, out);
    scheduledCall(nowMs, out);
    return out;
}

} // namespace afterglow
