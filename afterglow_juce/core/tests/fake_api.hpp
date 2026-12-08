/// @file fake_api.hpp
/// A model of the client API for the SDK's tests: licences, device
/// seats with credentials, floating leases and trials, answering with tokens it signs with
/// its own Ed25519 key. It follows the server's rules where the SDK depends on them: a token
/// lasts the 14-day grace (a denial an hour), never past a lease or an expiry; a second
/// activation on one device rotates its credential; a heartbeat never shortens a lease; a
/// wrong credential is NOT_ACTIVATED on a lease and DEVICE_CREDENTIAL_INVALID on release and
/// deactivation.
#pragma once

#include "afterglow/api_client.hpp"
#include "fakes.hpp"

#include <atomic>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace afterglow::test {

constexpr std::int64_t kGrace = std::int64_t{14} * 24 * 60 * 60;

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

/// The fake client API.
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
    bool trialOffered = true;      ///< The product offers a trial.
    std::int64_t trialSeconds = std::int64_t{14} * 24 * 60 * 60;
    /// Called with every answer's body before it is sent, to forge or garble it.
    std::function<void(std::string& body)> tamper;

    HttpResponse send(const HttpRequest& request) override;

    /// The seller removes a device's activation (the console's "deactivate").
    void removeSeat(const std::string& licenseId, const std::string& deviceId) {
        seats_[licenseId].erase(deviceId);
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
    /// Every request received.
    const std::vector<HttpRequest>& requests() const { return requests_; }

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
        std::string licenseId, device, nonce, credential, serial, deviceCode;
        std::int64_t duration = 0;
    };
    struct Grant {
        std::string device, userCode, serial;
        std::int64_t expiresAt = 0;
        bool denied = false, used = false;
    };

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
    HttpResponse answer(const Request& r, const std::string& sub, const std::string& code,
                        const FakeLicense* license, std::int64_t leaseUntil,
                        const std::string& credential = {}) const;
    int leasesHeldByOthers(const std::string& licenseId, const std::string& device) const;
    std::string newCredential();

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

/// The device ID a FakeFingerprint with this machine ID has, for the fake API's account.
std::string deviceIdFor(const std::string& machineId);

} // namespace afterglow::test
