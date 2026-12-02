/// @file licensing.cpp
/// The calls a plugin makes, and what their answers do to the licence in hand.
#include "afterglow/licensing.hpp"

#include "afterglow/fingerprint.hpp"
#include "licensing_events.hpp"

#include <utility>

namespace afterglow {
namespace {

Outcome failed(std::string_view code) {
    Outcome out;
    out.kind = Outcome::Kind::Failed;
    out.code = std::string(code);
    return out;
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
        break;
    case Answer::Kind::NoEntropy:
        out.kind = Outcome::Kind::Failed;
        out.code = "NO_ENTROPY";
        break;
    case Answer::Kind::Unreachable:
        out.kind = Outcome::Kind::Unreachable;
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

bool Licensing::ensureClient() {
    if (client_) {
        return true;
    }
    if (!validConfig(config_)) {
        return false;
    }
    const auto machine = ports_.fingerprint.machineId();
    const auto device =
        machine ? deviceId(config_.accountId, ports_.fingerprint.platformName(), *machine)
                : std::nullopt;
    if (!device) {
        return false;
    }
    client_.emplace(config_, *device, ports_.transport, ports_.entropy);
    return true;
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

void Licensing::answer(Op op, const Answer& a, std::int64_t nowMs, Outcome& out) {
    const bool newSeat = op == Op::Activate || op == Op::Trial;
    if (a.kind != Answer::Kind::Token) {
        describe(a, out);
        if (!newSeat) {
            ++failures_;
            lastFailureAt_ = ports_.clock.nowUnixSeconds();
        }
        return;
    }
    const bool valid = detail::isValid(a.claims);
    out.kind = valid ? Outcome::Kind::Ok : Outcome::Kind::Denied;
    out.code = a.claims.code;
    if (newSeat && !valid) {
        return; // a wrong serial or a used trial leaves the licence in hand alone
    }
    failures_ = valid ? 0 : failures_ + 1;
    lastFailureAt_ = valid ? 0 : ports_.clock.nowUnixSeconds();
    if (newSeat) {
        licenseId_ = a.claims.sub;
        credential_ = a.credential;
        floating_ = a.claims.leaseUntil != 0;
        released_ = false;
    }
    token_ = a.token;
    claims_ = a.claims;
    confirmNow_ = false;
    // Server time forgives a clock that once ran fast. An offline file's machine never syncs
    // its clock, so its mark starts from that clock instead.
    highWater_ = a.claims.offline ? ports_.clock.nowUnixSeconds() : a.claims.iat;
    const bool saved = persist(newSeat);
    if (newSeat) {
        unsaved_ = !saved; // the seat is taken either way; tick() writes it later
        if (!saved) {
            out.code = std::string(outcome::kNotSaved);
        }
    }
    apply(detail::eventFor(a.claims, newSeat, true, nowMs), out);
}

Outcome Licensing::activate(std::string_view serial, std::int64_t nowMs) {
    if (!ensureClient()) {
        return failed(outcome::kNoDeviceId);
    }
    Outcome out;
    out.transition.next = snapshot_;
    answer(Op::Activate, client_->activate(serial, ports_.clock.nowUnixSeconds()), nowMs, out);
    return out;
}

Outcome Licensing::startTrial(std::string_view email, std::int64_t nowMs) {
    if (!ensureClient()) {
        return failed(outcome::kNoDeviceId);
    }
    Outcome out;
    out.transition.next = snapshot_;
    answer(Op::Trial, client_->startTrial(email, ports_.clock.nowUnixSeconds()), nowMs, out);
    return out;
}

Outcome Licensing::lease(std::int64_t nowMs) {
    if (!client_ || licenseId_.empty() || !floating_) {
        return failed(outcome::kNoLicense);
    }
    released_ = false;
    Outcome out;
    out.transition.next = snapshot_;
    answer(Op::Lease, client_->lease(licenseId_, credential_, ports_.clock.nowUnixSeconds()), nowMs,
           out);
    return out;
}

Outcome Licensing::borrow(std::int64_t seconds, std::int64_t nowMs) {
    if (!client_ || licenseId_.empty() || !floating_) {
        return failed(outcome::kNoLicense);
    }
    Outcome out;
    out.transition.next = snapshot_;
    const auto now = ports_.clock.nowUnixSeconds();
    answer(Op::Lease, client_->borrow(licenseId_, credential_, seconds, now), nowMs, out);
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
    if (a.kind == Answer::Kind::Done) {
        released_ = true;
        failures_ = 0;
        apply(EventKind::LeaseRenewFailed, nowMs, out);
        out.transition.showNotice = false; // given back on purpose, not lost
    }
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
    if (ports_.lock.acquire(kLockTimeoutMs)) {
        const auto blob = ports_.storage.read();
        const auto file =
            blob.status == StoredBlob::Status::Found ? decodeLicenseCache(blob.blob) : std::nullopt;
        if (file && file->credential == credential_) {
            ports_.storage.remove();
        }
        ports_.lock.release();
    }
    forget();
    out.kind = Outcome::Kind::Ok;
    out.code.clear();
    apply(EventKind::Deactivated, nowMs, out);
    return out;
}

Outcome Licensing::tick(std::int64_t nowMs) {
    Outcome out;
    out.transition.next = snapshot_;
    if (grant_ && client_ && ports_.clock.nowUnixSeconds() >= grant_->nextPollAt) {
        return pollGrant(nowMs); // activation by account: its own tick
    }
    if (!client_ || (snapshot_.state == LicenseState::Loading && !floating_)) {
        return out; // load() first
    }
    sync(nowMs, out);
    checkTime(nowMs, out);
    scheduledCall(nowMs, out);
    return out;
}

} // namespace afterglow
