/// @file api_client.hpp
/// The client API calls, over the Transport port: each builds its request with a
/// fresh nonce, sends it, and reads the answer. Stateless: Licensing (licensing.hpp) decides
/// what to call and what the answer means for the licence.
///
/// Answers are trusted only through their signed token:
/// - A success must carry a token that verifyFor() accepts for this account, mode, product,
///   device, licence (none when activating or starting a trial) and the request's nonce.
///   Anything else, however it is shaped, is Unreachable: a forged or garbled answer gets
///   no more than a dropped connection would. One that carries a token all the same has the
///   code outcome::kNotTrusted, so the screen can say it was no trouble with the connection.
/// - The device credential is the one plain field used (it is not in the token). A valid
///   activation or trial without a usable one is Unreachable, with the same code.
/// - A 4xx is Refused, with the error's code ("DEVICE_CREDENTIAL_INVALID", ...). 408, 429,
///   5xx and status 0 are Unreachable: try again later. An Unreachable answer keeps the code
///   the server gave with it ("RATE_LIMITED" for a 429), so the screen can say why.
///
/// Call from a background thread: send() blocks.
#pragma once

#include "afterglow/device_details.hpp"
#include "afterglow/download.hpp"
#include "afterglow/ports.hpp"
#include "afterglow/token.hpp"
#include "afterglow/updates.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace afterglow {
namespace detail {
struct JsonValue;
} // namespace detail

/// The production API.
constexpr std::string_view kProductionApiBase = "https://api.afterglow.audio";

/// What a plugin build knows about its seller, built in at compile time.
struct ApiConfig {
    std::string accountId;      ///< "acc_...": the token's aud, and the fingerprint's scope.
    std::string productId;      ///< "prd_...": this plugin.
    std::string publishableKey; ///< "agpk_live_..." or "agpk_test_...".
    /// The account's signing keys: every key GET /v1/signing_keys lists (next, active and
    /// previous). Their IDs go with each activation, validation and trial, so the console can
    /// show how many computers trust a key before it starts signing.
    std::vector<PublicKey> keys;
    /// This computer, filled at run time by the adapter (empty: nothing is sent).
    DeviceDetails device;
};

/// The mode a publishable key carries, "live" or "test"; empty for anything that is not a
/// publishable key. Tokens are checked against it, so a build cannot pair a live key with
/// test tokens.
std::string_view keyMode(std::string_view publishableKey) noexcept;

/// Whether a build's configuration can work: Afterglow account and product IDs, a
/// publishable key and at least one signing key. A build that fails this could never
/// activate, so Licensing refuses it at load (outcome::kBadConfig) instead of failing quietly.
[[nodiscard]] bool validConfig(const ApiConfig& config) noexcept;

/// What the server answered.
struct Answer {
    enum class Kind {
        Token,       ///< claims holds a verified token: valid, or a denial with its code.
        Done,        ///< A call with no token (release, deactivate) succeeded.
        Refused,     ///< The server refused the request (4xx); errorCode says why.
        Unreachable, ///< No usable answer: no connection, 408, 429, 5xx, or a bad answer.
        NoEntropy,   ///< No random bytes for a nonce: nothing was sent.
        Waiting,     ///< A device grant not approved yet: poll again after interval seconds.
    };
    Kind kind = Kind::Unreachable; ///< What happened.
    int status = 0;                ///< The HTTP status, for logs; 0 when nothing came back.
    std::string token;             ///< When Token: the token, to keep in the licence file.
    Claims claims;                 ///< When Token: its verified claims.
    std::string credential;        ///< A valid activation's or trial's device credential.
    /// When Refused: the API error code, if it sent one. When Unreachable: the code the server
    /// gave with a 429 ("RATE_LIMITED"), a 5xx or a refusal of the build itself, if any, or
    /// outcome::kNotTrusted; empty when nothing of the API's came back.
    std::string errorCode;
    /// When Refused for a limit that resets (DEACTIVATION_LIMIT): when, Unix seconds; 0 if the
    /// answer did not say.
    std::int64_t resetsAtUnix = 0;
    std::int64_t interval = 0; ///< When Waiting: seconds until the next poll.
    /// When Refused or Unreachable: the seconds the server asked to be left alone for
    /// (Retry-After); 0 when it didn't say.
    std::int64_t retryAfterSeconds = 0;
};

/// Activation by account: what the plugin shows while the customer approves.
struct DeviceGrant {
    std::string deviceCode;      ///< The secret the plugin polls with. Never shown.
    std::string userCode;        ///< "KQ7-4MX": show it; the customer checks it on the page.
    std::string verificationUri; ///< The approval page.
    std::string verificationUriComplete; ///< The page with the code: open it, or offer to copy.
    std::int64_t expiresIn = 0;          ///< Seconds until the grant ends.
    std::int64_t interval = 5;           ///< Seconds between polls.
};

/// The answer to starting a device grant.
struct GrantAnswer {
    Answer::Kind kind = Answer::Kind::Unreachable; ///< Done (grant is set), Refused, Unreachable.
    int status = 0;
    std::string errorCode; ///< As Answer::errorCode.
    DeviceGrant grant;
};

/// The largest licence file migrate() sends: real ones are a few KiB, and a wrong path in the
/// plugin's hook mustn't send more.
constexpr std::size_t kMaxLegacyLicenseBytes = 16 * 1024;

/// A fresh request nonce: 32 random bytes, base64url. Nothing when entropy fails.
std::optional<std::string> newNonce(Entropy& entropy);

/// The header that carries a request's ID. The server keeps a safe one and logs under it, so
/// a call in the plugin's diagnostics matches the server's side of it.
constexpr std::string_view kRequestIdHeader = "Request-Id";

/// The header that says which SDK a call comes from (version.hpp), so the server's logs show
/// what is still in use. It decides nothing.
constexpr std::string_view kSdkVersionHeader = "Afterglow-Sdk";

/// A fresh request ID: "agr_" and 16 lowercase hex characters (8 random bytes). Nothing when
/// entropy fails; the request then goes without one.
std::optional<std::string> newRequestId(Entropy& entropy);

/// What starting a trial may carry besides the email. Set its fields by name: later versions add
/// to it.
struct TrialOptions {
    /// The user agreed to get the seller's news at the email address (an unticked box they
    /// ticked). Ignored without an email.
    bool news = false;
};

/// The client API, for one product on one device.
class ApiClient {
  public:
    /// deviceId is this machine's fingerprint (fingerprint.hpp). The references must outlive
    /// the client.
    ApiClient(ApiConfig config, std::string deviceId, Transport& transport, Entropy& entropy);

    /// POST /v1/client/activations: take a seat with a serial, as the customer typed it. Sends
    /// the config's DeviceDetails, as validate() does.
    Answer activate(std::string_view serial, std::int64_t nowUnix);
    /// POST /v1/client/migrations: take a seat with the licence file an earlier version of the
    /// plugin left on this computer, byte for byte (at most kMaxLegacyLicenseBytes). The
    /// seller's server decides; the answer reads as activate()'s.
    Answer migrate(std::string_view license, std::int64_t nowUnix);
    /// POST /v1/client/trials: start or resume this device's trial. email may be empty. news:
    /// the user ticked the box to get the seller's news; sent only with an email.
    Answer startTrial(std::string_view email, std::int64_t nowUnix,
                      const TrialOptions& options = {});
    /// POST .../validate: confirm the seat this device holds.
    /// credential is this device's (empty: none sent); with it, the server also records the
    /// device's details and last use, at most once a day. The answer is the same
    /// either way.
    Answer validate(std::string_view licenseId, std::string_view credential, std::int64_t nowUnix);
    /// POST .../leases: take or renew a floating seat (also the heartbeat).
    Answer lease(std::string_view licenseId, std::string_view credential, std::int64_t nowUnix);
    /// POST .../borrow: hold a floating seat offline for up to seconds (0: the policy's most).
    Answer borrow(std::string_view licenseId, std::string_view credential, std::int64_t seconds,
                  std::int64_t nowUnix);
    /// POST .../release: give a floating seat back, staying activated.
    Answer release(std::string_view licenseId, std::string_view credential);
    /// POST .../deactivate: free this device's seat. The API answers a repeat after success
    /// with DEVICE_CREDENTIAL_INVALID; the caller treats that as done.
    Answer deactivate(std::string_view licenseId, std::string_view credential);
    /// POST /v1/client/device_grants: starts activation by account, sending the
    /// config's DeviceDetails for the approval page.
    GrantAnswer startDeviceGrant();
    /// POST /v1/client/device_grants/poll: Waiting (with the interval), Refused with
    /// ACCESS_DENIED or GRANT_EXPIRED, or, once approved, the activation's Token exactly as
    /// activate() answers it, verified for this poll's nonce.
    Answer pollDeviceGrant(std::string_view deviceCode, std::int64_t nowUnix);
    /// POST /v1/client/device_grants/cancel: the plugin stopped waiting, so the code ends now
    /// and a late approval activates nothing. Best effort: true when the server answered 2xx.
    bool cancelDeviceGrant(std::string_view deviceCode);
    /// POST .../updates: whether a newer release is offered to this plugin at
    /// version on platform ("macos", "windows", "linux"), on channel ("" is stable), and
    /// covered by the licence. The device must hold a seat, as for validate().
    UpdateCheck checkUpdates(std::string_view licenseId, std::string_view version,
                             std::string_view platform, std::string_view channel);

    /// POST .../downloads/{artifact}/link: a short-lived URL to an update's installer, for a
    /// device holding a seat (proved by credential). Ready only with an https URL and an
    /// installer that installerShaped() accepts, whose ID is artifactId.
    DownloadLink downloadLink(std::string_view licenseId, std::string_view credential,
                              std::string_view artifactId);

    /// This device's ID, as sent.
    const std::string& deviceId() const noexcept { return deviceId_; }

  private:
    /// Sends body (a JSON object's members, without braces) to path, adding the product and
    /// device; then reads the answer as a token bound to licenseId and the nonce, if any.
    Answer call(const std::string& path, std::string members, std::string_view licenseId,
                bool withNonce, std::int64_t nowUnix);
    /// Sends one POST with the product and device added to members, and any extra headers.
    HttpResponse post(const std::string& path, const std::string& members,
                      const std::map<std::string, std::string>& extra = {});
    /// Reads a 2xx answer's token, bound to licenseId (empty: an activation's) and nonce.
    Answer tokenAnswer(const HttpResponse& response, const detail::JsonValue* doc,
                       std::string_view licenseId, const std::string& nonce,
                       std::int64_t nowUnix) const;

    ApiConfig config_;
    std::string deviceId_;
    Transport& transport_;
    Entropy& entropy_;
};

} // namespace afterglow
