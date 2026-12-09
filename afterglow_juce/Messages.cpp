// The screens' words. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {
namespace {

using T = ScreenText;

juce::String daysLeft(std::int64_t untilUnix, std::int64_t nowUnix, const T& t) {
    const auto days = std::max<std::int64_t>(0, (untilUnix - nowUnix + 86'399) / 86'400);
    return days == 1 ? t(Msg::DaysLeftOne) : t(Msg::DaysLeftOther, {{"days", juce::String(days)}});
}

juce::String twoDigits(int n) {
    return juce::String(n).paddedLeft('0', 2);
}
juce::String date(std::int64_t unix, const T& t) {
    const juce::Time time(unix * 1000);
    const auto month = static_cast<Msg>(static_cast<int>(Msg::Month1) + time.getMonth());
    return t(Msg::FormatDate, {{"day", juce::String(time.getDayOfMonth())},
                               {"month", t(month)},
                               {"year", juce::String(time.getYear())}});
}
juce::String dayMonth(std::int64_t unix, const T& t) {
    const juce::Time time(unix * 1000);
    const auto month = static_cast<Msg>(static_cast<int>(Msg::Month1) + time.getMonth());
    return t(Msg::FormatDayMonth,
             {{"day", juce::String(time.getDayOfMonth())}, {"month", t(month)}});
}
juce::String clock(std::int64_t unix, const T& t) {
    const juce::Time time(unix * 1000);
    return t(Msg::FormatTime,
             {{"hour", twoDigits(time.getHours())}, {"minute", twoDigits(time.getMinutes())}});
}
juce::String dateAndClock(std::int64_t unix, const T& t) {
    return t(Msg::FormatDateTime, {{"date", date(unix, t)}, {"time", clock(unix, t)}});
}
/// Two sentences, one after the other.
juce::String then(const juce::String& first, const juce::String& second, const T& t) {
    return t(Msg::FormatThen, {{"first", first}, {"second", second}});
}
/// A lease this long is a borrow: renewals keep it to minutes.
constexpr std::int64_t kBorrowedSeconds = std::int64_t{24} * 60 * 60;
bool floating(const View& v) {
    return v.snapshot.state == LicenseState::FloatingLeased ||
           v.snapshot.state == LicenseState::FloatingLeaseLost;
}

/// What a subscription's licence adds to the details: what was paid, or that it is owned.
juce::String subscriptionLine(const View& v, std::int64_t nowUnix, const T& t) {
    if (!v.isSubscription()) {
        return {};
    }
    if (v.ownedOutright()) {
        return t(Msg::SubscriptionOwned);
    }
    if (v.paidThroughUnix() > nowUnix) {
        return t(Msg::SubscriptionPaidUntil, {{"date", date(v.paidThroughUnix(), t)}});
    }
    // The licence's own end, not the token's exp: exp is at most the offline grace away, and
    // a longer grace would show a date that moves on at every check.
    return v.graceUntilUnix() > 0
               ? t(Msg::SubscriptionDueUntil, {{"date", date(v.graceUntilUnix(), t)}})
               : t(Msg::SubscriptionDue);
}

/// A server's or the SDK's code, and the message for it.
struct CodeText {
    std::string_view code;
    Msg message;
};
constexpr CodeText kCodes[] = {
    {"ACCESS_DENIED", Msg::OutcomeAccessDenied},
    {outcome::kNotTrusted, Msg::OutcomeNotTrusted},
    {"GRANT_EXPIRED", Msg::OutcomeGrantExpired},
    {outcome::kFileInvalid, Msg::OutcomeFileInvalid},
    {outcome::kNoRequest, Msg::OutcomeNoRequest},
    {LicenseController::kPreferenceNotSaved, Msg::OutcomePreferenceNotSaved},
    {LicenseController::kRequestNotWritten, Msg::OutcomeRequestNotWritten},
    {LicenseController::kFileNotRead, Msg::OutcomeFileNotRead},
    {"NOT_FOUND", Msg::OutcomeNotFound},
    {"TOO_MANY_ACTIVATIONS", Msg::OutcomeTooManyActivations},
    {"NO_SEATS_AVAILABLE", Msg::OutcomeNoSeats},
    {"TRIAL_USED", Msg::OutcomeTrialUsed},
    {"EXPIRED", Msg::OutcomeExpired},
    {"SUSPENDED", Msg::OutcomeRevoked},
    {"REVOKED", Msg::OutcomeRevoked},
    {"NOT_ACTIVATED", Msg::OutcomeNotActivated},
    {"BORROWED_SEAT_HELD", Msg::OutcomeBorrowedSeatHeld},
    {"DEACTIVATION_LIMIT", Msg::OutcomeDeactivationLimit},
    {"OFFLINE_FILE_HOLDS_SEAT", Msg::OutcomeOfflineFileHoldsSeat},
    {"BORROWING_NOT_ALLOWED", Msg::OutcomeBorrowingNotAllowed},
    {"RATE_LIMITED", Msg::OutcomeRateLimited},
    {outcome::kNoDeviceId, Msg::OutcomeNoDeviceId},
    {outcome::kBadConfig, Msg::OutcomeBadConfig},
    {outcome::kUnreadable, Msg::OutcomeUnreadable},
    {outcome::kNoLicense, Msg::OutcomeNoLicense},
};

juce::String expiredHeadline(const View& v, std::int64_t nowUnix, const T& t) {
    const auto& c = v.claims;
    // A trial whose token ran out offline (it lasts the offline grace) before the trial did:
    // it needs a connection, not a purchase.
    return v.clockBehind                      ? t(Msg::HeadlineClockBehind)
           : v.trialAwaitsConnection(nowUnix) ? t(Msg::HeadlineTrialOffline)
           : c && c->trial                    ? t(Msg::HeadlineTrialEnded)
           : v.isSubscription()               ? t(Msg::HeadlineSubscriptionLapsed)
                                              : t(Msg::HeadlineExpired);
}

} // namespace

juce::String headline(const View& v, std::int64_t nowUnix, const T& t) {
    if (v.migrating) {
        return t(Msg::HeadlineMigrating);
    }
    const auto& c = v.claims;
    switch (v.snapshot.state) {
    case LicenseState::Loading:
        return t(Msg::HeadlineLoading);
    case LicenseState::Unlicensed:
        return t(Msg::HeadlineUnlicensed);
    case LicenseState::Trial:
        return c ? t(Msg::HeadlineTrialDays,
                     {{"days_left", daysLeft(v.trialEndUnix(), nowUnix, t)}})
                 : t(Msg::HeadlineTrial);
    case LicenseState::Licensed:
        return t(Msg::HeadlineLicensed);
    case LicenseState::GracePeriod:
        return c ? t(Msg::HeadlineGraceUntil, {{"date", dayMonth(c->exp, t)}})
                 : t(Msg::HeadlineGrace);
    case LicenseState::Expired:
        return expiredHeadline(v, nowUnix, t);
    case LicenseState::Revoked:
        return t(Msg::HeadlineRevoked);
    case LicenseState::FloatingLeased:
        return t(Msg::HeadlineFloating);
    case LicenseState::FloatingLeaseLost:
        return v.seatGivenBack ? t(Msg::HeadlineSeatGivenBack) : t(Msg::HeadlineNoSeat);
    }
    return {};
}

juce::String outcomeMessage(const Outcome& o, const T& t) {
    using K = Outcome::Kind;
    if (o.kind == K::Idle) {
        return {};
    }
    if (o.kind == K::Unreachable) {
        return t(Msg::OutcomeUnreachable);
    }
    const std::string& c = o.code;
    if (c == outcome::kNotSaved) {
        return t(Msg::OutcomeNotSaved);
    }
    if (c == LicenseController::kRequestSaved) {
        return t(Msg::OutcomeRequestSaved);
    }
    if (o.kind == K::Ok || o.kind == K::Waiting) {
        return {};
    }
    for (const auto& known : kCodes) {
        if (c == known.code) {
            return t(known.message);
        }
    }
    return t(Msg::OutcomeOther, {{"code", c.empty() ? t(Msg::OutcomeNoCode) : juce::String(c)}});
}

juce::String resultMessage(const View& v, const T& t) {
    // A migration that found no licence says nothing: the screen is as on any first start.
    if (v.lastAction == Action::Migrate && v.last.kind != Outcome::Kind::Ok) {
        return {};
    }
    if (v.last.kind != Outcome::Kind::Ok) {
        if (v.last.code == "BORROWED_SEAT_HELD" && v.borrowHeldUntil > 0) {
            return t(Msg::ResultBorrowedSeatHeldUntil,
                     {{"date_time", dateAndClock(v.borrowHeldUntil, t)}});
        }
        if (v.last.code == "DEACTIVATION_LIMIT" && v.last.resetsAtUnix > 0) {
            return t(Msg::ResultDeactivationLimitUntil,
                     {{"date_time", dateAndClock(v.last.resetsAtUnix, t)}});
        }
        // The server's answer to a trial when it finds no trial policy for the product in the
        // key's mode: a product without a trial, but also a product ID not in the account, or a
        // test key with a live product. The words hold for all three.
        if (v.last.code == "NOT_FOUND" && v.lastAction == Action::Trial) {
            return t(Msg::ResultNoTrial);
        }
        if (v.last.code == "EXPIRED" && v.lastAction == Action::Check &&
            !(v.claims && v.claims->trial)) {
            return t(Msg::ResultStillExpired, {{"time", clock(v.lastAtUnix, t)}});
        }
        return outcomeMessage(v.last, t);
    }
    switch (v.lastAction) {
    case Action::Check:
        return t(floating(v) ? Msg::ResultCheckedSeat : Msg::ResultChecked,
                 {{"time", clock(v.lastAtUnix, t)}});
    case Action::Lease:
        return t(Msg::ResultLeased);
    case Action::Release: // the headline says it was given back
        // A borrow given back early still counts on the server until its end.
        return v.last.seatFreesAtUnix > 0
                   ? t(Msg::ResultReleasedEarly,
                       {{"date_time", dateAndClock(v.last.seatFreesAtUnix, t)}})
                   : t(Msg::ResultReleased);
    case Action::Borrow:
        return v.claims ? t(Msg::ResultBorrowedUntil,
                            {{"date_time", dateAndClock(v.claims->leaseUntil, t)}})
                        : t(Msg::ResultBorrowed);
    case Action::Deactivate:
        return t(Msg::ResultRemoved);
    case Action::None:
    case Action::Activate:
    case Action::Trial:
    case Action::OfflineRequest:
    case Action::OfflineImport:
    case Action::SignIn:
    case Action::CancelSignIn:
    case Action::Download: // never the last action: its progress has a line of its own
        break;             // the headline already says it
    case Action::Migrate:
        return t(Msg::ResultMigrated);
    case Action::BetaUpdates:
        return t(v.betaUpdates ? Msg::ResultBetaOn : Msg::ResultBetaOff);
    case Action::SkipUpdate:
        return t(Msg::ResultUpdateSkipped, {{"version", juce::String(v.skippedVersion)}});
    }
    return outcomeMessage(v.last, t);
}

namespace {

juce::String floatingDetails(const View& v, std::int64_t nowUnix, const T& t) {
    const auto& c = v.claims;
    if (v.snapshot.state == LicenseState::FloatingLeaseLost) {
        return !v.seatGivenBack ? t(Msg::DetailsRetrying)
               : v.borrowHeldUntil > nowUnix
                   ? t(Msg::DetailsGivenBackUntil,
                       {{"date_time", dateAndClock(v.borrowHeldUntil, t)}})
                   : t(Msg::DetailsStaysSetUp);
    }
    juce::String line =
        c && c->leaseUntil - nowUnix > kBorrowedSeconds
            ? t(Msg::DetailsBorrowedUntil, {{"date_time", dateAndClock(c->leaseUntil, t)}})
            : t(Msg::DetailsSeatRenews);
    if (v.borrowHeldUntil > nowUnix) {
        line = then(line, t(Msg::DetailsBorrowHeld), t);
    }
    if (const auto sub = subscriptionLine(v, nowUnix, t); sub.isNotEmpty()) {
        line = then(sub, line, t);
    }
    return line;
}

} // namespace

juce::String detailsLine(const View& v, std::int64_t nowUnix, const T& t) {
    juce::String line;
    const auto& c = v.claims;
    switch (v.snapshot.state) {
    case LicenseState::FloatingLeased:
    case LicenseState::FloatingLeaseLost:
        line = floatingDetails(v, nowUnix, t);
        break;
    case LicenseState::Licensed:
        line = c && c->offline ? t(Msg::DetailsOfflineFile, {{"date", date(c->exp, t)}})
               : c ? t(Msg::DetailsLastChecked, {{"date_time", dateAndClock(c->validatedAt, t)}})
                   : juce::String();
        if (const auto sub = subscriptionLine(v, nowUnix, t); sub.isNotEmpty()) {
            line = line.isEmpty() ? sub : then(sub, line, t);
        }
        break;
    case LicenseState::Trial:
        line = c ? t(Msg::DetailsTrialEnds, {{"date", date(v.trialEndUnix(), t)}}) : juce::String();
        break;
    case LicenseState::Loading:
    case LicenseState::Unlicensed:
    case LicenseState::GracePeriod:
    case LicenseState::Expired:
    case LicenseState::Revoked:
        break; // the headline says it all
    }
    if (!v.licenseId.empty()) {
        line += (line.isEmpty() ? "" : "\n") +
                t(Msg::DetailsLicence, {{"id", juce::String(v.licenseId)}});
    }
    return line;
}

std::int64_t nextScreenChange(const View& v, std::int64_t nowUnix) {
    std::int64_t at = kNever;
    const auto after = [&at, nowUnix](std::int64_t when) {
        if (when > nowUnix) {
            at = std::min(at, when);
        }
    };
    after(v.borrowHeldUntil); // Remove comes back; the details line drops the borrow
    if (const auto& c = v.claims) {
        // daysLeft() is ceil((exp - now) / day): it drops when exp - now reaches a whole day.
        if (const std::int64_t end = v.trialEndUnix();
            v.snapshot.state == LicenseState::Trial && end > nowUnix) {
            after(end - (end - nowUnix - 1) / 86'400 * 86'400);
        }
        if (v.trialAwaitsConnection(nowUnix)) {
            after(c->trialUntil); // "needs a connection" becomes "has ended"
        }
        if (floating(v)) {
            after(c->leaseUntil - kBorrowedSeconds); // the details line stops saying borrowed
        }
        if (v.snapshot.state == LicenseState::Licensed ||
            v.snapshot.state == LicenseState::FloatingLeased) {
            after(c->paidThrough); // "paid until" becomes "payment due"
        }
    }
    return at;
}

UpdateLine updateLine(const View& v, const T& t) {
    if (!v.update) {
        return {};
    }
    const UpdateCheck& u = *v.update;
    if (u.kind == UpdateCheck::Kind::Available && u.update) {
        const juce::String version(u.update->version);
        if (fromSellerOnly(v, *u.update)) { // a trial's: no installer, nothing on the portal
            return {t(Msg::UpdateFromSeller, {{"version", version}}),
                    v.buyLink().empty() ? juce::String() : t(Msg::UpdateBuy)};
        }
        return {t(Msg::UpdateAvailable, {{"version", version}}),
                t(Msg::UpdateDownload, {{"version", version}})};
    }
    if (u.kind == UpdateCheck::Kind::NotCovered && u.newest) {
        return {t(Msg::UpdateNotCovered, {{"version", juce::String(u.newest->version)}}),
                t(Msg::UpdateSeeUpgrade)};
    }
    return {};
}

juce::String formatDate(std::int64_t unix, const T& t) {
    return date(unix, t);
}

juce::String formatDateTime(std::int64_t unix, const T& t) {
    return dateAndClock(unix, t);
}

} // namespace afterglow::juce_adapter
