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
    retryAfter_ = a.retryAfterSeconds;
    if (a.kind != Answer::Kind::Token) {
        detail::describe(a, out);
        const bool ownCheck = op == Op::Validate || op == Op::Lease;
        if (wire::refusesBuild(a.errorCode) || (ownCheck && wire::stopsChecks(a))) {
            noteBuildRefusal(a.errorCode, out);
        }
        if (!newSeat) {
            noteFailure(sentAt, nowMs);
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
        if (snapshot_.state == LicenseState::Loading) {
            apply(EventKind::LeaseRenewFailed, nowMs, out); // no seat to be had: settled
        }
        noteFailure(sentAt, nowMs);
        return;
    }
    // A live answer was signed between the request's leaving and the answer's arrival, so the
    // skew lies between this clock's two readings then, less its iat. The least of those: an
    // answer held for days, by the network or a sleeping laptop, says nothing against the
    // clock. An offline file's machine never reaches the server, so only its own clock counts.
    const std::int64_t least = sentAt - a.claims.iat;
    const std::int64_t most = std::max(least, ports_.clock.nowUnixSeconds() - a.claims.iat);
    skew_ = a.claims.offline ? 0 : std::clamp<std::int64_t>(0, least, most);
    skewMeasured_ = skewMeasured_ || !a.claims.offline;
    pace_.reset(); // the mark starts again from this answer
    if (valid) {
        failures_ = 0;
    } else {
        noteFailure(sentAt, nowMs);
    }
    if (newSeat) {
        licenseId_ = a.claims.sub;
        credential_ = a.credential;
        floating_ = a.claims.leaseUntil != 0;
        released_ = false;
        borrowedUntil_ = 0;
        contentClaim_.clear();   // sealed to the seat it came with
        pendingRequest_.clear(); // the seat it asked for, or one instead of it
        requestOwed_ = false;
        unknown_.clear();  // about the seat before
        loadOwed_ = false; // this seat's file replaces whatever is there
        removeOwed_.clear();
        droppedSeat_.clear();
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
        hold(a.token, a.claims);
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
    const bool saved = persist(newSeat ? Write::NewSeat : Write::Merge);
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
    if (!saved && valid && op == Op::Borrow) { // a launch offline would find no seat
        out.code = std::string(outcome::kNotSaved);
    }
    apply(eventInHand(newSeat, true, nowMs), out);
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
    if (loadOwed_) {
        loadAgain(nowMs, out);
    }
    if (snapshot_.state != LicenseState::Loading || floating_) {
        sync(nowMs, out); // another format may have activated since the last tick
    }
    if (const StoredBlob blob = ports_.storage.read();
        blob.status == StoredBlob::Result::Failed ||
        (blob.status == StoredBlob::Result::Found && newerLicenseCache(blob.blob))) {
        out.kind = Outcome::Kind::Failed; // a bought licence may be in it: not to be replaced
        out.code = std::string(outcome::kUnreadable);
        return out;
    }
    if (holdsBoughtLicense()) {
        out.kind = Outcome::Kind::Refused;
        out.code = std::string(outcome::kLicenseHeld);
        return out;
    }
    const auto sent = ports_.clock.nowUnixSeconds();
    answer(Op::Trial, client_->startTrial(email, sent, options), sent, nowMs, out);
    return out;
}

bool Licensing::holdsBoughtLicense() const {
    if (licenseId_.empty()) {
        return false;
    }
    const auto word =
        claims_ ? claims_ : verifySigned(token_, config_.keys, storedExpect(licenseId_));
    if (!word) {
        return floating_; // a seat given back keeps no token; anything else proves nothing
    }
    return !word->trial && !detail::leavesTrial(*word) && word->code != "NOT_FOUND";
}

Outcome Licensing::lease(std::int64_t nowMs) {
    if (!client_ || licenseId_.empty() || !floating_) {
        return failed(outcome::kNoLicense);
    }
    Outcome out;
    out.transition.next = snapshot_;
    if (!syncSeat(nowMs, out)) {
        return out;
    }
    released_ = false;
    seatAsked_ = true;
    const auto sent = ports_.clock.nowUnixSeconds();
    answer(Op::Lease, client_->lease(licenseId_, credential_, sent), sent, nowMs, out);
    seatAsked_ = false;
    return out;
}

Outcome Licensing::borrow(std::int64_t seconds, std::int64_t nowMs) {
    if (!client_ || licenseId_.empty() || !floating_) {
        return failed(outcome::kNoLicense);
    }
    Outcome out;
    out.transition.next = snapshot_;
    if (!syncSeat(nowMs, out)) {
        return out;
    }
    seatAsked_ = true;
    const auto now = ports_.clock.nowUnixSeconds();
    answer(Op::Borrow, client_->borrow(licenseId_, credential_, seconds, now), now, nowMs, out);
    seatAsked_ = false;
    return out;
}

Outcome Licensing::tick(std::int64_t nowMs) {
    Outcome out;
    out.transition.next = snapshot_;
    seenMs_ = nowMs;
    if (loadOwed_) {
        loadAgain(nowMs, out);
    }
    if (client_ && (snapshot_.state != LicenseState::Loading || floating_)) { // load() first
        sync(nowMs, out);
        checkTime(nowMs, out);
        recheck(nowMs, out);
        scheduledCall(nowMs, out);
    }
    // The poll of a sign-in comes last, in a tick with nothing else to say: a poll is due at
    // almost every tick while one waits, and a seat in use still has to be renewed meanwhile.
    const bool quiet = out.kind == Outcome::Kind::Idle && !out.transition.changed;
    if (quiet && grant_ && client_ && grantDueIn() == 0) {
        return pollGrant(nowMs);
    }
    return out;
}

} // namespace afterglow
