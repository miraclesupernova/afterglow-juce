// The screens' words. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {
namespace {

juce::String daysLeft(std::int64_t untilUnix, std::int64_t nowUnix) {
    const auto days = std::max<std::int64_t>(0, (untilUnix - nowUnix + 86'399) / 86'400);
    return days == 1 ? juce::String("1 day left") : juce::String(days) + " days left";
}

juce::String date(std::int64_t unix) {
    return juce::Time(unix * 1000).toString(true, false);
}
juce::String clock(std::int64_t unix) {
    return juce::Time(unix * 1000).formatted("%H:%M");
}
juce::String dateAndClock(std::int64_t unix) {
    return date(unix) + " " + clock(unix);
}
/// A lease this long is a borrow: renewals keep it to minutes.
constexpr std::int64_t kBorrowedSeconds = std::int64_t{24} * 60 * 60;
bool floating(const View& v) {
    return v.snapshot.state == LicenseState::FloatingLeased ||
           v.snapshot.state == LicenseState::FloatingLeaseLost;
}

/// What a subscription's licence adds to the details: what was paid, or that it is owned.
juce::String subscriptionLine(const View& v, std::int64_t nowUnix) {
    if (!v.isSubscription()) {
        return {};
    }
    if (v.ownedOutright()) {
        return "Yours for good: every payment is made.";
    }
    if (v.paidThroughUnix() > nowUnix) {
        return "Subscription paid until " + date(v.paidThroughUnix()) + ".";
    }
    // The licence's own end, not the token's exp: exp is at most the offline grace away, and
    // a longer grace would show a date that moves on at every check.
    return v.graceUntilUnix() > 0
               ? "Subscription payment due: works until " + date(v.graceUntilUnix()) + "."
               : juce::String("Subscription payment due: renew to keep using it.");
}

} // namespace

juce::String headline(const View& v, std::int64_t nowUnix) {
    if (v.migrating) {
        return "Looking for your licence from an earlier version...";
    }
    const auto& c = v.claims;
    switch (v.snapshot.state) {
    case LicenseState::Loading:
        return "Checking your licence...";
    case LicenseState::Unlicensed:
        return "Not activated on this computer";
    case LicenseState::Trial:
        return c ? "Trial: " + daysLeft(c->exp, nowUnix) : juce::String("Trial");
    case LicenseState::Licensed:
        return "Licensed";
    case LicenseState::GracePeriod:
        return c ? "Offline: keeps working until " + date(c->exp)
                 : juce::String("Offline: working from the saved licence");
    case LicenseState::Expired:
        return v.clockBehind   ? "This computer's clock is behind: set it right, or connect once"
               : c && c->trial ? "Your trial has ended"
               : v.isSubscription() ? "Your subscription has lapsed"
                                    : juce::String("Your licence has expired");
    case LicenseState::Revoked:
        return "This licence is suspended or revoked: please contact the seller";
    case LicenseState::FloatingLeased:
        return "Licensed: using a shared seat";
    case LicenseState::FloatingLeaseLost:
        return v.seatGivenBack ? "Seat given back: the plugin is silent"
                               : "No shared seat free right now";
    }
    return {};
}

juce::String outcomeMessage(const Outcome& o) {
    using K = Outcome::Kind;
    if (o.kind == K::Idle) {
        return {};
    }
    if (o.kind == K::Unreachable) {
        return "Couldn't reach the licence server. Check your connection and try again.";
    }
    const std::string& c = o.code;
    if (c == outcome::kNotSaved) {
        return "Activated, but the licence file couldn't be saved yet. It will be retried.";
    }
    if (c == LicenseController::kRequestSaved) {
        return "Request saved. On a computer that's online, open the seller's activation page "
               "with your serial and this file, then load the licence file you get here.";
    }
    if (o.kind == K::Ok || o.kind == K::Waiting) {
        return {};
    }
    if (c == "ACCESS_DENIED") {
        return "The request was denied in the browser. Nothing changed.";
    }
    if (c == outcome::kNotTrusted) {
        return "The licence server's answer couldn't be verified. Check this computer's date and "
               "time, then sign in with your account again.";
    }
    if (c == "GRANT_EXPIRED") {
        return "The code expired before it was approved. Choose Sign in with your account to get "
               "a new one.";
    }
    if (c == outcome::kFileInvalid) {
        return "That licence file doesn't answer this computer's latest request. Make a new "
               "request file and try again.";
    }
    if (c == outcome::kNoRequest) {
        return "Save a request file first: the licence file must answer it.";
    }
    if (c == LicenseController::kPreferenceNotSaved) {
        return "That setting couldn't be saved on this computer. Check the folder's permissions.";
    }
    if (c == LicenseController::kRequestNotWritten) {
        return "The request file couldn't be saved there. Choose another folder.";
    }
    if (c == LicenseController::kFileNotRead) {
        return "That file couldn't be read as a licence file.";
    }
    if (c == "NOT_FOUND") {
        return "That serial wasn't found. Check it and try again.";
    }
    if (c == "TOO_MANY_ACTIVATIONS") {
        return "This licence is active on its maximum number of computers. Deactivate one, "
               "then try again.";
    }
    if (c == "NO_SEATS_AVAILABLE") {
        return "Every seat of this licence is in use. Try again when one is free.";
    }
    if (c == "TRIAL_USED") {
        return "The trial on this computer has already been used.";
    }
    if (c == "EXPIRED") {
        return "This licence has expired.";
    }
    if (c == "SUSPENDED" || c == "REVOKED") {
        return "This licence is suspended or revoked. Please contact the seller.";
    }
    if (c == "NOT_ACTIVATED") {
        return "This computer is no longer activated. Enter your serial again.";
    }
    if (c == "BORROWED_SEAT_HELD") {
        return "This computer holds a borrowed seat until the borrow ends; the seller can free "
               "it sooner.";
    }
    if (c == "OFFLINE_FILE_HOLDS_SEAT") {
        return "This computer was activated with an offline licence file; only the seller can "
               "free its seat before the file ends.";
    }
    if (c == "BORROWING_NOT_ALLOWED") {
        return "This licence doesn't allow borrowing a seat to use offline.";
    }
    if (c == "RATE_LIMITED") {
        return "Too many attempts. Wait a minute, then try again.";
    }
    if (c == outcome::kNoDeviceId) {
        return "This computer's ID can't be read, so it can't be activated. Please contact the "
               "seller.";
    }
    if (c == outcome::kBadConfig) {
        return "This build of the plugin is misconfigured (BAD_CONFIG). Please contact the "
               "seller.";
    }
    if (c == outcome::kUnreadable) {
        return "The saved licence couldn't be read. Activate again to replace it.";
    }
    if (c == outcome::kNoLicense) {
        return "There is no licence on this computer to do that with.";
    }
    return "Something went wrong (" + juce::String(c.empty() ? "no code" : c) +
           "). Please try again, or contact the seller.";
}

juce::String resultMessage(const View& v) {
    // A migration that found no licence says nothing: the screen is as on any first start.
    if (v.lastAction == Action::Migrate && v.last.kind != Outcome::Kind::Ok) {
        return {};
    }
    if (v.last.kind != Outcome::Kind::Ok) {
        if (v.last.code == "BORROWED_SEAT_HELD" && v.borrowHeldUntil > 0) {
            return "This computer holds a borrowed seat until " + dateAndClock(v.borrowHeldUntil) +
                   "; the seller can free it sooner.";
        }
        // The server's answer to a trial when it finds no trial policy for the product in the
        // key's mode: a product without a trial, but also a product ID not in the account, or a
        // test key with a live product. The words hold for all three.
        if (v.last.code == "NOT_FOUND" && v.lastAction == Action::Trial) {
            return "No trial is available for this plugin.";
        }
        if (v.last.code == "EXPIRED" && v.lastAction == Action::Check &&
            !(v.claims && v.claims->trial)) {
            return "Checked with the licence server at " + clock(v.lastAtUnix) +
                   ": it has still expired. After renewing, check again.";
        }
        return outcomeMessage(v.last);
    }
    switch (v.lastAction) {
    case Action::Check:
        return "Checked with the licence server at " + clock(v.lastAtUnix) +
               (floating(v) ? ": your seat is renewed." : ": your licence is active.");
    case Action::Lease:
        return "You have a seat. It goes back to the pool when you close the plugin.";
    case Action::Release: // the headline says it was given back
        // A borrow given back early still counts on the server until its end.
        return v.last.seatFreesAtUnix > 0 ? "Given back early: others can use the seat from " +
                                                dateAndClock(v.last.seatFreesAtUnix) +
                                                ", when the borrow would have ended."
                                          : juce::String("Others can use the seat now.");
    case Action::Borrow:
        return v.claims ? "Borrowed until " + dateAndClock(v.claims->leaseUntil) +
                              ": the seat stays on this computer, even offline."
                        : juce::String("Borrowed.");
    case Action::Deactivate:
        return "Removed from this computer. To use it here again, enter your serial or sign in "
               "with your account.";
    case Action::None:
    case Action::Activate:
    case Action::Trial:
    case Action::OfflineRequest:
    case Action::OfflineImport:
    case Action::SignIn:
    case Action::CancelSignIn:
        break; // the headline already says it
    case Action::Migrate:
        return "Your licence from the earlier version was carried over.";
    case Action::BetaUpdates:
        return v.betaUpdates ? "You'll be offered beta versions too."
                             : "You'll be offered stable versions only.";
    }
    return outcomeMessage(v.last);
}

juce::String detailsLine(const View& v, std::int64_t nowUnix) {
    juce::String line;
    const auto& c = v.claims;
    switch (v.snapshot.state) {
    case LicenseState::FloatingLeased:
        line = c && c->leaseUntil - nowUnix > kBorrowedSeconds
                   ? "Borrowed until " + dateAndClock(c->leaseUntil) + ": works offline until then."
                   : juce::String("Your seat renews while the plugin is open, and goes back to "
                                  "the pool when you close it.");
        if (v.borrowHeldUntil > nowUnix) {
            line += " Until the borrow ends, only the seller can remove it from this computer.";
        }
        if (const auto sub = subscriptionLine(v, nowUnix); sub.isNotEmpty()) {
            line = sub + " " + line;
        }
        break;
    case LicenseState::FloatingLeaseLost:
        line =
            !v.seatGivenBack ? juce::String("Retrying on its own; choose Take a seat to try now.")
            : v.borrowHeldUntil > nowUnix
                ? "Given back early: others can use the seat from " +
                      dateAndClock(v.borrowHeldUntil) +
                      ". Until then only the seller can remove it from this computer; choose "
                      "Take a seat to use it here again."
                : juce::String("This computer stays set up: choose Take a seat to use it again.");
        break;
    case LicenseState::Licensed:
        line = c && c->offline ? "Activated by licence file: works until " + date(c->exp) + "."
               : c             ? "Last checked " + dateAndClock(c->validatedAt) + "."
                               : juce::String();
        if (const auto sub = subscriptionLine(v, nowUnix); sub.isNotEmpty()) {
            line = sub + " " + line;
        }
        break;
    case LicenseState::Loading:
    case LicenseState::Unlicensed:
    case LicenseState::Trial:
    case LicenseState::GracePeriod:
    case LicenseState::Expired:
    case LicenseState::Revoked:
        break; // the headline says it all
    }
    if (!v.licenseId.empty()) {
        line += (line.isEmpty() ? "" : "\n") + juce::String("Licence ") + v.licenseId;
    }
    return line;
}

std::int64_t nextScreenChange(const View& v, std::int64_t nowUnix) {
    std::int64_t at = kNever;
    const auto after = [&at, nowUnix](std::int64_t t) {
        if (t > nowUnix) {
            at = std::min(at, t);
        }
    };
    after(v.borrowHeldUntil); // Remove comes back; the details line drops the borrow
    if (const auto& c = v.claims) {
        // daysLeft() is ceil((exp - now) / day): it drops when exp - now reaches a whole day.
        if (v.snapshot.state == LicenseState::Trial && c->exp > nowUnix) {
            after(c->exp - (c->exp - nowUnix - 1) / 86'400 * 86'400);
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

UpdateLine updateLine(const View& v) {
    if (!v.update) {
        return {};
    }
    const UpdateCheck& u = *v.update;
    if (u.kind == UpdateCheck::Kind::Available && u.update) {
        return {"Version " + juce::String(u.update->version) + " is available.",
                "Download " + juce::String(u.update->version)};
    }
    if (u.kind == UpdateCheck::Kind::NotCovered && u.newest) {
        return {"Version " + juce::String(u.newest->version) +
                    " is out; your licence's updates ended before it.",
                "See upgrade"};
    }
    return {};
}

} // namespace afterglow::juce_adapter
