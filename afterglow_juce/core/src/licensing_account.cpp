/// @file licensing_account.cpp
/// Activation by account: the plugin shows a code, the customer approves it in the
/// browser, and a poll then activates as a serial would.
#include "afterglow/licensing.hpp"
#include "api_wire.hpp"

#include <algorithm>

namespace afterglow {

std::int64_t Licensing::grantDueIn() const noexcept {
    return std::max<std::int64_t>(0, grant_->grant.interval - secondsSinceSeen(grant_->answered));
}

Outcome Licensing::beginAccountSignIn(std::int64_t nowMs) {
    Outcome out;
    out.transition.next = snapshot_;
    if (!ensureClient()) {
        out.kind = Outcome::Kind::Failed;
        out.code = std::string(validConfig(config_) ? outcome::kNoDeviceId : outcome::kBadConfig);
        return out;
    }
    cancelAccountSignIn(); // a new code replaces the old: the old one ends at the server
    const std::int64_t sent = ports_.clock.nowUnixSeconds();
    const GrantAnswer a = client_->startDeviceGrant();
    switch (a.kind) {
    case Answer::Kind::Done: {
        const Moment now = answeredAt(sent, nowMs);
        grant_ = PendingGrant{a.grant, now, now.wallUnix + a.grant.expiresIn,
                              now.monoMs + a.grant.expiresIn * 1000};
        out.kind = Outcome::Kind::Waiting;
        out.code = "AUTHORIZATION_PENDING";
        break;
    }
    case Answer::Kind::Refused:
        out.kind = Outcome::Kind::Refused;
        out.code = a.errorCode;
        break;
    case Answer::Kind::Token:
    case Answer::Kind::Unreachable:
    case Answer::Kind::NoEntropy:
    case Answer::Kind::Waiting:
        out.kind = Outcome::Kind::Unreachable;
        out.code = a.errorCode; // why, when the server said (RATE_LIMITED)
        if (wire::refusesBuild(out.code)) {
            noteBuildRefusal(out.code, out);
        }
        break;
    }
    return out;
}

void Licensing::cancelAccountSignIn() {
    if (!grant_) {
        return;
    }
    const std::string deviceCode = grant_->grant.deviceCode;
    grant_.reset(); // first: whatever the call answers, nothing is polled again
    if (ensureClient()) {
        (void)client_->cancelDeviceGrant(deviceCode);
    }
}

std::optional<AccountSignIn> Licensing::accountSignIn() const {
    if (!grant_) {
        return std::nullopt;
    }
    const DeviceGrant& g = grant_->grant;
    return AccountSignIn{g.userCode, g.verificationUri, g.verificationUriComplete,
                         grant_->expiresAtUnix};
}

Outcome Licensing::pollGrant(std::int64_t nowMs) {
    Outcome out;
    out.transition.next = snapshot_;
    out.accountSignIn = true;
    const std::int64_t now = ports_.clock.nowUnixSeconds();
    if (nowMs >= grant_->expiresAtMs) { // after a sleep, the server says so
        grant_.reset();
        out.kind = Outcome::Kind::Denied;
        out.code = "GRANT_EXPIRED";
        return out;
    }
    const Answer a = client_->pollDeviceGrant(grant_->grant.deviceCode, now);
    // The next poll counts from the answer, not the question: a reply's time spent in flight
    // must not bring it early (the server answers SLOW_DOWN and the interval only grows), and
    // a request that timed out must not be followed by another at once.
    grant_->answered = answeredAt(now, nowMs);
    switch (a.kind) {
    case Answer::Kind::Waiting:
        grant_->grant.interval = a.interval;
        out.kind = Outcome::Kind::Waiting;
        out.code = a.errorCode;
        return out;
    case Answer::Kind::Unreachable:
        if (a.errorCode == outcome::kNotTrusted) {
            // An answer came, but its token did not verify: the server has used the grant.
            // (A page that is no answer of the server's, a hotel's or a proxy's sign-in page
            // with a 200, has used nothing: the poll goes on below.)
            grant_.reset();
            out.kind = Outcome::Kind::Failed;
            out.code = std::string(outcome::kNotTrusted);
            return out;
        }
        [[fallthrough]];
    case Answer::Kind::NoEntropy: // try again until it expires
        out.kind = Outcome::Kind::Unreachable;
        out.code = a.errorCode;
        if (wire::refusesBuild(out.code)) {
            noteBuildRefusal(out.code, out);
        }
        return out;
    case Answer::Kind::Refused:
        grant_.reset();
        out.kind = Outcome::Kind::Denied; // ACCESS_DENIED, GRANT_EXPIRED: start again
        out.code = a.errorCode.empty() ? "GRANT_EXPIRED" : a.errorCode;
        return out;
    case Answer::Kind::Done:
    case Answer::Kind::Token:
        break;
    }
    grant_.reset(); // used: a refusal (no free seat) ends it too
    answer(Op::Activate, a, now, nowMs, out);
    return out;
}

} // namespace afterglow
