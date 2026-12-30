// The diagnostics report and lines. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {
namespace {

const char* actionName(Action a) {
    switch (a) {
    case Action::Nothing:
        return "none";
    case Action::Activate:
        return "activate";
    case Action::Trial:
        return "trial";
    case Action::Check:
        return "check";
    case Action::Lease:
        return "lease";
    case Action::Borrow:
        return "borrow";
    case Action::Release:
        return "release";
    case Action::Deactivate:
        return "deactivate";
    case Action::OfflineRequest:
        return "offline request";
    case Action::OfflineImport:
        return "offline import";
    case Action::SignIn:
        return "sign in";
    case Action::CancelSignIn:
        return "cancel sign in";
    case Action::BetaUpdates:
        return "beta updates";
    case Action::Migrate:
        return "migrate";
    case Action::SkipUpdate:
        return "skip update";
    case Action::Download:
        return "download";
    }
    return "?";
}

/// The download's phase, version and outcome. The file's name only: its folder's path holds
/// the user's name.
juce::String downloadLine(const DownloadView& d) {
    const juce::String version(d.version);
    switch (d.phase) {
    case DownloadView::Phase::Idle:
        return "none";
    case DownloadView::Phase::Asking:
        return version + ": asking for the link";
    case DownloadView::Phase::Downloading:
        return version + ": " + juce::String(d.percent()) + "% of " + juce::String(d.size) +
               " bytes";
    case DownloadView::Phase::Saved:
        return version + ": saved as " + d.file.getFileName();
    case DownloadView::Phase::Failed:
        return version + ": failed, " + juce::String(d.failure);
    }
    return "?";
}

const char* kindName(Outcome::Kind k) {
    switch (k) {
    case Outcome::Kind::Ok:
        return "ok";
    case Outcome::Kind::Denied:
        return "denied";
    case Outcome::Kind::Refused:
        return "refused";
    case Outcome::Kind::Unreachable:
        return "unreachable";
    case Outcome::Kind::Failed:
        return "failed";
    case Outcome::Kind::Idle:
        return "idle";
    case Outcome::Kind::Waiting:
        return "waiting";
    }
    return "?";
}

const char* problemText(DeviceIdentity::Problem p) {
    switch (p) {
    case DeviceIdentity::Problem::NoProblem:
        return "";
    case DeviceIdentity::Problem::NoMachineId:
        return "the system gave no machine ID";
    case DeviceIdentity::Problem::Unusable:
        return "the machine ID is malformed or shared by many machines";
    case DeviceIdentity::Problem::BadConfig:
        return "the build's configuration is invalid (BAD_CONFIG)";
    }
    return "";
}

juce::String yesNo(bool b) {
    return b ? "yes" : "no";
}

juce::String utcOffset(int seconds) {
    const int minutes = std::abs(seconds) / 60;
    return juce::String("UTC") + (seconds < 0 ? "-" : "+") +
           juce::String(minutes / 60).paddedLeft('0', 2) + ":" +
           juce::String(minutes % 60).paddedLeft('0', 2);
}

/// "  Key: value", or nothing when value is empty.
void line(juce::String& out, const char* key, const juce::String& value) {
    if (value.isNotEmpty()) {
        out << "  " << key << ": " << value << "\n";
    }
}

void build(juce::String& out, const Diagnostics& d) {
    const auto& b = d.facts.build; // never b.name: the computer's name is personal
    out << "\nBuild\n";
    line(out, "Plugin version", b.pluginVersion);
    line(out, "Format", b.format);
    line(out, "Host", b.host);
    line(out, "OS", b.os);
    line(out, "API", d.facts.apiBase);
}

void seller(juce::String& out, const Diagnostics& d) {
    juce::StringArray kids;
    for (const auto& k : d.config.keys) {
        kids.add(k.id);
    }
    out << "\nSeller\n";
    line(out, "Account", d.config.accountId);
    line(out, "Product", d.config.productId);
    line(out, "Mode", juce::String(std::string(keyMode(d.config.publishableKey))));
    line(out, "Signing keys", kids.joinIntoString(" "));
}

void device(juce::String& out, const DeviceIdentity& d) {
    out << "\nDevice\n";
    const bool sellerRefused =
        d.basis == DeviceIdentity::Basis::Seller && d.problem == DeviceIdentity::Problem::Unusable;
    line(out, "Device ID",
         !d.deviceId.empty()                               ? juce::String(d.deviceId)
         : d.problem == DeviceIdentity::Problem::NoProblem ? juce::String("not read yet")
         : sellerRefused
             ? juce::String("none, the plugin's own machine ID was refused (its resolver threw, "
                            "or the ID isn't 16 to 256 printable ASCII characters, not all one)")
             : juce::String("none, ") + problemText(d.problem));
    juce::String by = juce::String(std::string(d.source.empty() ? "unknown" : d.source));
    if (d.basis == DeviceIdentity::Basis::ComputerName) {
        by << ", as " << problemText(d.platformProblem);
    }
    line(out, "Identified by",
         by + " (" + d.platform + ", fingerprint spec v" + juce::String(d.spec) + ")");
}

void licence(juce::String& out, const View& v) {
    out << "\nLicence\n";
    line(out, "State", toString(v.snapshot.state));
    line(out, "Licence ID", v.licenseId);
    if (const auto& c = v.claims) {
        juce::StringArray kind;
        for (const auto& [on, name] : {std::pair{c->trial, "trial"},
                                       {c->offline, "offline"},
                                       {c->subscription, "subscription"},
                                       {c->owned, "owned"},
                                       {c->leaseUntil > 0, "floating"}}) {
            if (on) {
                kind.add(name);
            }
        }
        line(out, "Kind", kind.joinIntoString(", "));
        line(out, "Answer", c->code);
        line(out, "Entitlements", c->ent);
        line(out, "Issued", isoTime(c->iat));
        line(out, "Validated", isoTime(c->validatedAt));
        line(out, "Expires", isoTime(c->exp));
        line(out, "Lease until", c->leaseUntil > 0 ? isoTime(c->leaseUntil) : juce::String());
        line(out, "Paid through", c->paidThrough > 0 ? isoTime(c->paidThrough) : juce::String());
        line(out, "Grace until", c->graceUntil > 0 ? isoTime(c->graceUntil) : juce::String());
        line(out, "Trial until", c->trialUntil > 0 ? isoTime(c->trialUntil) : juce::String());
    }
    line(out, "Clock behind", v.clockBehind ? juce::String("yes") : juce::String());
    line(out, "Server refuses this build", juce::String(v.serviceProblem));
    if (v.lastAction != Action::Nothing || v.last.kind != Outcome::Kind::Idle) {
        line(out, "Last action",
             juce::String(actionName(v.lastAction)) + " at " + isoTime(v.lastAtUnix) + ": " +
                 kindName(v.last.kind) + (v.last.code.empty() ? "" : " " + v.last.code));
    }
}

void storage(juce::String& out, const Diagnostics& d) {
    out << "\nStorage\n";
    line(out, "Folder",
         d.facts.folder.empty() ? juce::String("none") : juce::String(d.facts.folder));
    line(out, "Folder exists", yesNo(d.facts.folderExists));
    line(out, "Licence file", yesNo(d.facts.fileExists));
    line(out, "Waiting to save", d.unsaved ? juce::String("yes") : juce::String());
    line(out, "Last failure",
         d.storageFailure.empty()
             ? juce::String("none")
             : juce::String(d.storageFailure) + " at " + isoTime(d.storageFailureAtUnix));
}

} // namespace

juce::String isoTime(std::int64_t unixSeconds) {
    if (unixSeconds == 0) {
        return "-";
    }
    // UTC by arithmetic (days to a civil date, H. Hinnant's algorithm): juce::Time's getters
    // are local time.
    const std::int64_t days = (unixSeconds >= 0 ? unixSeconds : unixSeconds - 86'399) / 86'400;
    const std::int64_t secs = unixSeconds - days * 86'400;
    const std::int64_t z = days + 719'468;
    const std::int64_t era = (z >= 0 ? z : z - 146'096) / 146'097;
    const std::int64_t doe = z - era * 146'097;
    const std::int64_t yoe = (doe - doe / 1'460 + doe / 36'524 - doe / 146'096) / 365;
    const std::int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const std::int64_t mp = (5 * doy + 2) / 153;
    const std::int64_t day = doy - (153 * mp + 2) / 5 + 1;
    const std::int64_t month = mp < 10 ? mp + 3 : mp - 9;
    const std::int64_t year = yoe + era * 400 + (month <= 2 ? 1 : 0);
    return juce::String::formatted("%04d-%02d-%02dT%02d:%02d:%02dZ", static_cast<int>(year),
                                   static_cast<int>(month), static_cast<int>(day),
                                   static_cast<int>(secs / 3'600), static_cast<int>(secs / 60 % 60),
                                   static_cast<int>(secs % 60));
}

juce::String callLine(const CallRecord& c) {
    juce::String s = isoTime(c.atUnix) + " " + c.method + " " + c.path + " " +
                     (c.status == 0 ? juce::String("no answer") : juce::String(c.status)) + " " +
                     juce::String(c.ms) + " ms";
    return c.requestId.empty() ? s : s + " " + c.requestId;
}

juce::String stateLine(std::int64_t atUnix, std::optional<LicenseState> from, LicenseState to,
                       const std::string& code) {
    juce::String s = isoTime(atUnix) + " state " +
                     (from ? juce::String(toString(*from)) + " -> " : juce::String()) +
                     toString(to);
    return code.empty() ? s : s + " (" + code + ")";
}

juce::String diagnosticsReport(const View& v, std::int64_t nowUnix) {
    const Diagnostics& d = v.diagnostics;
    juce::String out =
        "Afterglow JUCE SDK " + juce::String(std::string(kSdkVersion)) + " diagnostics\n";
    out << "Copied: " << isoTime(nowUnix) << "\nScreen as of: " << isoTime(v.nowUnix)
        << " (this computer is " << utcOffset(d.utcOffsetSeconds) << ")\n";
    build(out, d);
    seller(out, d);
    device(out, d.device);
    licence(out, v);
    storage(out, d);
    out << "\nRecent calls, newest first\n";
    if (d.facts.calls.empty()) {
        out << "  none\n";
    }
    for (const auto& c : d.facts.calls) {
        out << "  " << callLine(c) << "\n";
    }
    out << "\nSettings\n";
    line(out, "Beta updates", v.betaUpdates ? juce::String("on") : juce::String("off"));
    line(out, "Skipped version",
         v.skippedVersion.empty() ? juce::String("none") : juce::String(v.skippedVersion));
    line(out, "Update download", downloadLine(v.download));
    line(out, "Migration settled", yesNo(d.migrationSettled));
    line(out, "Trial offered", yesNo(v.trialOffered));
    // The seller's link, not the customer's: safe to show, and why Buy is missing if it is.
    line(out, "Buy link",
         v.buyUrl.empty()      ? juce::String("none")
         : v.buyLink().empty() ? "refused, not an https link: " + juce::String(v.buyUrl)
                               : juce::String(v.buyUrl));
    return out;
}

} // namespace afterglow::juce_adapter
