/// @file outcome.hpp
/// What Licensing answers its caller: what a call did, the SDK's own codes for it, and how this
/// computer is identified.
#pragma once

#include "afterglow/license_state.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace afterglow {

/// Outcome codes of the SDK's own, beside the API's result and error codes.
namespace outcome {
constexpr std::string_view kBadConfig = "BAD_CONFIG";       ///< validConfig() fails: a build bug.
constexpr std::string_view kNoDeviceId = "NO_DEVICE_ID";    ///< No usable machine ID.
constexpr std::string_view kNoLicense = "NO_LICENSE";       ///< Nothing to validate or free.
constexpr std::string_view kUnreadable = "FILE_UNREADABLE"; ///< The licence file was not read.
constexpr std::string_view kNoEntropy = "NO_ENTROPY";       ///< No random bytes for a nonce.
constexpr std::string_view kFileInvalid = "LICENSE_FILE_INVALID"; ///< Not a file for this request.
constexpr std::string_view kNoRequest = "NO_OFFLINE_REQUEST";     ///< No device request to answer.
constexpr std::string_view kNotSaved = "FILE_NOT_SAVED"; ///< The licence file was not written.
/// The licensing thread ended early: a function of the plugin's own threw, or there was no memory.
/// What it last published stands until the plugin is loaded again.
constexpr std::string_view kStopped = "LICENSING_STOPPED";
/// An earlier version's licence file empty or over kMaxLegacyLicenseBytes: not sent.
constexpr std::string_view kLegacySize = "LEGACY_LICENSE_SIZE";
/// The server answered with a token this build can't verify or use: signed with a key it doesn't
/// have, or saying something it is too old to read. The connection is fine; a newer version of the
/// plugin is what helps.
constexpr std::string_view kNotTrusted = "ANSWER_NOT_TRUSTED";
/// The server's own, kept for the day it needs it: this version of the plugin is too old for the
/// licence server, and the customer has to install a newer one.
constexpr std::string_view kUpgradeRequired = "CLIENT_UPGRADE_REQUIRED";
/// deactivate(): this computer's licence is forgotten, but the server counts a seat of another
/// activation of this computer. Activating here again and then deactivating frees it.
constexpr std::string_view kSeatStillHeld = "SEAT_STILL_HELD";
/// startTrial(): this computer has a licence already, which the trial would replace.
constexpr std::string_view kLicenseHeld = "LICENSE_HELD";
} // namespace outcome

/// How this computer is identified (fingerprint.hpp): what diagnostics show of it, never the
/// machine ID, the seller's ID or the computer's name.
struct DeviceIdentity {
    /// What the device ID is derived from.
    enum class Basis {
        Platform,     ///< The platform's machine ID ("agd1_").
        Seller,       ///< The seller's own ID, from Fingerprint::sellerId ("agp1_").
        ComputerName, ///< The computer's name, the seller's fallback ("agn1_").
    };
    enum class Problem {
        NoProblem,   ///< deviceId is set.
        NoMachineId, ///< The platform gave none.
        Unusable,    ///< Malformed, or a placeholder many machines share.
        BadConfig,   ///< The build's configuration is invalid (BAD_CONFIG): no ID to derive.
    };
    std::string deviceId;    ///< "agd1_..." (or agp1_, agn1_), or empty with a problem.
    std::string platform;    ///< "macos", "windows", "linux".
    std::string_view source; ///< machineIdSource(platform), or what basis names.
    int spec = 0;            ///< kFingerprintSpec.
    Basis basis = Basis::Platform;
    Problem problem = Problem::NoProblem; ///< About basis: why it gave no ID.
    /// With Basis::ComputerName: why the platform's machine ID wasn't used.
    Problem platformProblem = Problem::NoProblem;
};

/// What one call did, for the controller and the UI.
struct Outcome {
    enum class Kind {
        Ok,          ///< Done: a valid token, or a release or deactivation.
        Denied,      ///< The server answered with a denial; code says which.
        Refused,     ///< The server refused the request (4xx, or a seat its policy doesn't
                     ///< give: BORROWING_NOT_ALLOWED, LICENSE_NOT_FLOATING); code says which.
                     ///< The licence in hand stays as it is.
        Unreachable, ///< No usable answer; try again later. code says why when the server did
                     ///< ("RATE_LIMITED": too many calls, wait a minute; "INVALID_API_KEY":
                     ///< it refuses this build's key; kUpgradeRequired) or when its answer
                     ///< didn't verify (kNotTrusted), else it is empty.
        Failed,      ///< A local failure; code is one of outcome::.
        Idle,        ///< Nothing was due.
        Waiting,     ///< Activation by account: not approved yet (code says which wait).
    };
    Kind kind = Kind::Idle;
    std::string code;      ///< "VALID", a denial or error code, or an outcome:: code.
    Transition transition; ///< What the state did (changed is false when nothing did).
    /// A tick that polled activation by account: the UI shows its outcome (approved, denied,
    /// expired) as it would a command's.
    bool accountSignIn = false;
    /// release() of a borrowed seat: the server keeps counting it until then, the borrow's
    /// end (server time, Unix seconds), so others can use it only from then. 0: the seat is
    /// free for others now.
    std::int64_t seatFreesAtUnix = 0;
    /// Refused with DEACTIVATION_LIMIT: when the month's deactivations start again (Unix
    /// seconds, UTC); 0 when the server did not say.
    std::int64_t resetsAtUnix = 0;
};

/// Activation by account in progress: what the plugin shows while the customer
/// approves in the browser.
struct AccountSignIn {
    std::string userCode;                ///< "KQ7-4MX".
    std::string verificationUri;         ///< The approval page.
    std::string verificationUriComplete; ///< With the code: open it, or offer to copy it.
    std::int64_t expiresAtUnix = 0;      ///< When the code stops working.
};

/// A device request for an air-gapped machine (offline_file.hpp), and how making it went.
struct OfflineRequest {
    Outcome outcome;  ///< Ok; FILE_NOT_SAVED when only this run remembers its nonce.
    std::string text; ///< The request file's text, for the customer to carry; empty on failure.
};

} // namespace afterglow
