/// @file fake_api.hpp
/// A model of the client API for the SDK's tests: licences, device
/// seats with credentials, floating leases and trials, answering with tokens it signs with
/// its own Ed25519 key. It follows the server's rules where the SDK depends on them: a token
/// lasts the 14-day grace (a denial an hour), never past a lease or an expiry; a second
/// activation on one device rotates its credential; a heartbeat never shortens a lease; a
/// wrong credential is NOT_ACTIVATED on a lease and DEVICE_CREDENTIAL_INVALID on release and
/// deactivation. Before any route it checks what the server checks, in its order: the
/// publishable key, a suspended account, the body's shape, the rate limit
/// (fake_api_gate.cpp).
#pragma once

#include "afterglow/api_client.hpp"
#include "afterglow/content.hpp"
#include "fakes.hpp"

#include <atomic>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace afterglow::test {

constexpr std::int64_t kGrace = std::int64_t{14} * 24 * 60 * 60;

/// The fake server's account, product, signing key ID and publishable key.
constexpr const char* kFakeAccount = "acc_01jdq8m5x3t0b6s8m4w2c9v7ra";
constexpr const char* kFakeProduct = "prd_01jdq8m5x3t0b6s8m4w2c9v7ra";
constexpr const char* kFakeKid = "sgk_test_1";
constexpr const char* kFakeKey = "agpk_test_fake";

/// An error answer in the API's shape.
HttpResponse apiError(int status, const std::string& code);

/// Whether the server takes text as a trial's email: one plain address (a local part, "@" and
/// a domain; no display name, angle brackets, spaces or control characters; no dot first, last
/// or doubled in either) of at most 254 bytes.
bool plainAddress(const std::string& text);

/// One licence on the fake server.
struct FakeLicense {
    std::string id;             ///< "lic_...".
    std::string serial;         ///< Matched exactly.
    std::string code = "VALID"; ///< What it answers while the device holds a seat.
    int maxActivations = 2;
    bool floating = false;
    int seats = 2;
    std::int64_t leaseSeconds = 900;
    bool borrowing = true; ///< The policy allows borrowing (max_borrow_seconds > 0).
    bool trial = false;
    /// Deactivations the customer has left this month (the policy's cap); -1: no cap.
    int deactivationsLeft = -1;
    std::int64_t expiresAt = 0;    ///< 0: never.
    std::string ent;               ///< Entitlement codes, sorted, space-separated (valid only).
    std::string entUntil;          ///< Those with an end of their own (valid only).
    std::int64_t updatesUntil = 0; ///< Coverage, Unix seconds; 0: none (valid only).
    std::int64_t maxMajor = 0;     ///< Coverage; 0: none (valid only).
    /// The owner's claims as the server writes them, each led by a comma (valid only).
    std::string ownerClaims;
    /// Sold by subscription: paid through paidThrough (Unix seconds), or owned for good. On
    /// every token about it, valid or denied, as the server's.
    bool subscription = false;
    std::int64_t paidThrough = 0;
    bool owned = false;
};

/// The fake client API. Requests may come from several threads; what a test sets is set while
/// none is on its way, unless it says "Any thread".
class FakeApi : public Transport {
  public:
    explicit FakeApi(const FakeClock& serverClock);

    /// The plugin build's configuration for this server: account, product, mode, key.
    ApiConfig config() const;

    /// Adds a licence sold with serial.
    FakeLicense& addLicense(const std::string& serial, bool floating = false);
    /// The licence with this ID.
    FakeLicense& license(const std::string& id);

    std::atomic<bool> down{false}; ///< Every request fails with status 0. Any thread.
    /// A network in the way (a hotel's sign-in page, a proxy) answers every request itself,
    /// with this; the server never hears of it.
    std::optional<HttpResponse> inTheWay;
    /// The merchant revoked the build's publishable key: 401 INVALID_API_KEY. Any thread.
    std::atomic<bool> keyRevoked{false};
    /// Too many calls from this network: 429 RATE_LIMITED. Any thread.
    std::atomic<bool> rateLimited{false};
    /// The server can't answer: 503 UNAVAILABLE. Any thread.
    std::atomic<bool> unavailable{false};
    /// The account is suspended: 503 UNAVAILABLE on every route that would start something
    /// new (activations, trials, device grants, updates, downloads); a licence already sold
    /// keeps validating, leasing and deactivating.
    bool suspended = false;
    /// Every request that passes the key answers this error instead of its route's.
    struct Refusal {
        int status = 0;
        std::string code;
    };
    std::optional<Refusal> refuseWith;
    /// An activation answers this result code, signed, whatever the serial (none when empty).
    std::string denyWith;
    /// The product's released content keys, newest first: in every valid token whose request
    /// proves its credential.
    std::vector<ContentKey> contentKeys;
    bool trialOffered = true; ///< The product offers a trial.
    std::int64_t trialSeconds = std::int64_t{14} * 24 * 60 * 60;
    /// Called with every answer's body before it is sent, to forge or garble it.
    std::function<void(std::string& body)> tamper;

    /// The next request is served, and its answer lost on the way back (status 0).
    bool loseAnswer = false;

    HttpResponse send(const HttpRequest& request) override;

    /// The seller removes a device's activation (the console's "deactivate").
    void removeSeat(const std::string& licenseId, const std::string& deviceId) {
        seats_[licenseId].erase(deviceId);
    }

    /// Whether the device holds a seat of the licence.
    bool holdsSeat(const std::string& licenseId, const std::string& deviceId) {
        return seats_[licenseId].count(deviceId) != 0;
    }

    /// The customer's connected machine answers a device request with the serial
    /// (POST /v1/client/offline_activations): the licence file's text, lasting seconds, and
    /// the seat it holds. Empty when the serial or the request is wrong. seconds 0 signs a
    /// token without offline: true, which the server never puts in a file.
    std::string offlineLicenseFile(const std::string& serial, const std::string& request,
                                   std::int64_t seconds);

    /// Activation by account: the customer approves the grant showing userCode on
    /// the licence sold with serial, or denies it, in the browser.
    void approveGrant(const std::string& userCode, const std::string& serial);
    void denyGrant(const std::string& userCode);
    /// Whether the grant showing userCode is over (cancelled, expired or used).
    bool grantEnded(const std::string& userCode) const;
    /// POST /v1/client/migrations: the seller's server, as an earlier version's
    /// licence file (its bytes) to the serial it says the file is; a file not here is not
    /// theirs. The migration then activates as that serial would.
    std::map<std::string, std::string> legacyFiles;
    /// The last licence file POST /v1/client/migrations received, decoded.
    std::string lastLegacyFile;
    /// What POST .../updates answers: its body, as the server would send it.
    std::string updatesBody = R"({"code":"UP_TO_DATE","update":null,"newest":null})";
    /// What POST .../downloads/{id}/link answers a device holding a seat, proved by the
    /// Afterglow-Device-Credential header (anything else: 403 NO_SEAT).
    std::string linkBody;
    /// A code the link answers 403 with even for a seat (TRIAL_NO_DOWNLOAD); none when empty.
    std::string linkRefusal;

    /// What POST /v1/client/device_grants answers next: the grant's seconds and interval.
    std::int64_t grantSeconds = 900;
    std::int64_t grantInterval = 5;

    /// Requests whose path ends with suffix.
    int calls(const std::string& suffix) const;
    /// Every request received. For a test on one thread, or once every worker has ended.
    const std::vector<HttpRequest>& requests() const { return requests_; }
    /// The same, copied: for a test whose worker may be sending.
    std::vector<HttpRequest> received() const {
        const std::lock_guard<std::recursive_mutex> lock(m_);
        return requests_;
    }

    /// Signs payload (a claims object) as the server would.
    std::string sign(const std::string& payload) const;
    /// Replaces the first from with to in an answer body's token payload, and signs it again:
    /// a token the server could have signed, with one claim changed. An empty from re-signs.
    void resign(std::string& body, const std::string& from, const std::string& to) const;

  private:
    struct Seat {
        std::string credential;
        std::int64_t leaseUntil = 0;
        std::int64_t borrowUntil = 0; ///< Set by the borrow endpoint only.
        bool returned = false;        ///< A borrow given back early: counted until leaseUntil.
    };
    struct Request {
        std::string licenseId, device, nonce, credential, serial, deviceCode, email;
        std::int64_t duration = 0;
    };
    struct Grant {
        std::string device, userCode, serial;
        std::int64_t expiresAt = 0;
        bool denied = false, used = false;
    };

    /// What the server answers before the route runs, or nothing when the request passes.
    std::optional<HttpResponse> gate(const HttpRequest& http, const detail::JsonValue* doc) const;

    HttpResponse startGrant(const Request& r);
    HttpResponse pollGrant(const Request& r);
    HttpResponse cancelGrant(const Request& r);

    HttpResponse activate(const Request& r);
    HttpResponse migrate(Request r, const std::string& license);
    HttpResponse trial(const Request& r);
    HttpResponse validate(const Request& r);
    HttpResponse lease(const Request& r, bool borrow);
    HttpResponse release(const Request& r, bool deactivate);

    /// The token for a decision about licence (sub may be empty) on r's device.
    std::string token(const Request& r, const std::string& sub, const std::string& code,
                      const FakeLicense* license, std::int64_t leaseUntil,
                      std::int64_t offlineUntil = 0) const;
    /// The content_keys claim of a valid token about sub, led by a comma; empty for none.
    std::string contentClaim(const Request& r, const std::string& sub) const;
    HttpResponse answer(const Request& r, const std::string& sub, const std::string& code,
                        const FakeLicense* license, std::int64_t leaseUntil,
                        const std::string& credential = {}) const;
    int leasesHeldByOthers(const std::string& licenseId, const std::string& device) const;
    std::string newCredential();

    /// Held for a whole request: two controllers' workers may send at once. Recursive, as a
    /// test's tamper() may ask the server something.
    mutable std::recursive_mutex m_;
    const FakeClock& clock_;
    std::uint8_t secret_[64]{};
    std::uint8_t public_[32]{};
    std::deque<FakeLicense> licenses_; // a deque: addLicense()'s references stay valid
    std::map<std::string, std::map<std::string, Seat>> seats_; // licence -> device -> seat
    std::map<std::string, std::string> trials_;                // device -> trial licence
    std::map<std::string, Grant> grants_;                      // device code -> grant
    std::vector<HttpRequest> requests_;
    int minted_ = 0;
};

/// plain, sealed with key as `afterglow content seal` does.
std::string sealedContent(const ContentKey& key, const std::string& plain);

/// The device ID a FakeFingerprint with this machine ID has, for the fake API's account.
std::string deviceIdFor(const std::string& machineId);

} // namespace afterglow::test
