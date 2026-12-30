// The sentence for a command's outcome, by its code. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {
namespace {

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
    {"SERIAL_MALFORMED", Msg::OutcomeNotFound}, // a typo: the server refuses its check symbol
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
    {"EMAIL_INVALID", Msg::OutcomeEmailInvalid},
    {"SERIAL_EMPTY", Msg::OutcomeNotFound},
    {"DEVICE_CREDENTIAL_INVALID", Msg::OutcomeNotActivated},
    {"LICENSE_NOT_FLOATING", Msg::OutcomeNotFloating},
    {"OFFLINE_NOT_ALLOWED", Msg::OutcomeOfflineNotAllowed},
    // The server refusing what this build sends: nothing the customer typed.
    {"INVALID_PRODUCT_ID", Msg::OutcomeBuildRefused},
    {"PRODUCT_NOT_FOUND", Msg::OutcomeBuildRefused},
    {"INVALID_REQUEST", Msg::OutcomeRequestRefused},
    {"INVALID_DEVICE", Msg::OutcomeRequestRefused},
    {"INVALID_NONCE", Msg::OutcomeRequestRefused},
    {"INVALID_LICENSE_ID", Msg::OutcomeRequestRefused},
    {"LEGACY_LICENSE_ENCODING", Msg::OutcomeRequestRefused},
    {"RATE_LIMITED", Msg::OutcomeRateLimited},
    {outcome::kUpgradeRequired, Msg::OutcomeUpgradeRequired},
    {"INVALID_API_KEY", Msg::OutcomeBuildRefused},
    {"API_KEY_KIND_NOT_ALLOWED", Msg::OutcomeBuildRefused},
    {"MISSING_CREDENTIALS", Msg::OutcomeBuildRefused},
    {"UNAVAILABLE", Msg::OutcomeServerTrouble},
    {"INTERNAL", Msg::OutcomeServerTrouble},
    {outcome::kNoDeviceId, Msg::OutcomeNoDeviceId},
    {outcome::kBadConfig, Msg::OutcomeBadConfig},
    {outcome::kUnreadable, Msg::OutcomeUnreadable},
    {outcome::kStopped, Msg::OutcomeStopped},
    {outcome::kNoLicense, Msg::OutcomeNoLicense},
    {outcome::kLicenseHeld, Msg::OutcomeLicenseHeld},
    {outcome::kSeatStillHeld, Msg::OutcomeSeatStillHeld},
};

/// The message for code, or nothing when it has none of its own.
const Msg* messageFor(std::string_view code) {
    for (const auto& known : kCodes) {
        if (code == known.code) {
            return &known.message;
        }
    }
    return nullptr;
}

} // namespace

detail::ServiceWords detail::serviceWords(const std::string& serviceProblem) {
    if (serviceProblem == outcome::kUpgradeRequired) {
        return {Msg::DetailsUpgradeRequired, Msg::CalloutUpgradeRequiredUntil,
                Msg::CalloutUpgradeRequired};
    }
    if (serviceProblem == outcome::kNotTrusted) {
        return {Msg::DetailsNotTrusted, Msg::CalloutNotTrustedUntil, Msg::CalloutNotTrusted};
    }
    return {Msg::DetailsBuildRefused, Msg::CalloutBuildRefusedUntil, Msg::CalloutBuildRefused};
}

juce::String outcomeMessage(const Outcome& o, const ScreenText& t) {
    using K = Outcome::Kind;
    if (o.kind == K::Idle) {
        return {};
    }
    const std::string& c = o.code;
    const ScreenText::Args code{{"code", juce::String(c)}};
    if (o.kind == K::Unreachable) {
        // When the server answered, its code says why: the connection is fine, so the
        // customer is told to wait, or to update this build, not to check it.
        const Msg* known = messageFor(c);
        return known != nullptr ? t(*known, code) : t(Msg::OutcomeUnreachable);
    }
    if (c == outcome::kNotSaved) {
        // Giving a seat back or removing the licence fails with it, and the seat is free all the
        // same; a new seat is held, and saved later.
        return t(o.kind == K::Failed ? Msg::OutcomeReleaseNotSaved : Msg::OutcomeNotSaved);
    }
    if (c == LicenseController::kRequestSaved) {
        return t(Msg::OutcomeRequestSaved);
    }
    if (o.kind == K::Ok || o.kind == K::Waiting) {
        return {};
    }
    if (const Msg* known = messageFor(c)) {
        return t(*known, code);
    }
    return t(Msg::OutcomeOther, {{"code", c.empty() ? t(Msg::OutcomeNoCode) : juce::String(c)}});
}

} // namespace afterglow::juce_adapter
