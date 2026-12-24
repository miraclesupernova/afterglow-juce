// What the customer does away from the plugin, in the fake API: device grants (codes to show,
// polls while waiting, and the activation an approval brings at the poll, once) and the
// offline licence file their connected machine brings back.
#include "afterglow/offline_file.hpp"
#include "fake_api.hpp"
#include "json.hpp"

#include <algorithm>
#include <ctime>
#include <string>

namespace afterglow::test {
namespace {

std::string q(const std::string& s) {
    return detail::jsonQuote(s);
}

} // namespace

HttpResponse FakeApi::startGrant(const Request& r) {
    const int n = static_cast<int>(grants_.size());
    std::string code = "agdg_";
    for (int i = 0; i < 32; ++i) {
        code.push_back("abcdefghijklmnopqrstuvwxyz234567"[(n * 7 + i) % 32]);
    }
    const std::string user = std::string("KQ7-4M") + "23456789ABCDEFGH"[n % 16];
    grants_[code] = Grant{r.device, user, {}, clock_.nowUnixSeconds() + grantSeconds};
    std::string body =
        "{\"device_code\":" + q(code) + ",\"user_code\":" + q(user) +
        ",\"verification_uri\":\"https://portal.example.com/activate\"" +
        ",\"verification_uri_complete\":\"https://portal.example.com/activate?code=" + user +
        "\",\"expires_in\":" + std::to_string(grantSeconds) +
        ",\"interval\":" + std::to_string(grantInterval) + "}";
    if (tamper) {
        tamper(body);
    }
    return {200, body};
}

HttpResponse FakeApi::pollGrant(const Request& r) {
    const auto it = grants_.find(r.deviceCode);
    const auto status = [this](const std::string& code) {
        return HttpResponse{200, "{\"valid\":false,\"code\":" + q(code) +
                                     ",\"interval\":" + std::to_string(grantInterval) + "}"};
    };
    if (it == grants_.end() || it->second.device != r.device || it->second.used ||
        clock_.nowUnixSeconds() >= it->second.expiresAt) {
        return status("GRANT_EXPIRED");
    }
    Grant& g = it->second;
    if (g.denied) {
        return status("ACCESS_DENIED");
    }
    if (g.serial.empty()) {
        return status("AUTHORIZATION_PENDING");
    }
    g.used = true; // the activation happens at this poll, once
    Request activation = r;
    activation.serial = g.serial;
    return activate(activation);
}

HttpResponse FakeApi::cancelGrant(const Request& r) {
    const auto it = grants_.find(r.deviceCode);
    if (it != grants_.end() && it->second.device == r.device && !it->second.used) {
        it->second.expiresAt = std::min(it->second.expiresAt, clock_.nowUnixSeconds());
    }
    return {204, {}}; // the same answer whether or not the code was one
}

bool FakeApi::grantEnded(const std::string& userCode) const {
    for (const auto& [code, g] : grants_) {
        if (g.userCode == userCode) {
            return g.used || clock_.nowUnixSeconds() >= g.expiresAt;
        }
    }
    return true;
}

void FakeApi::approveGrant(const std::string& userCode, const std::string& serial) {
    for (auto& [code, g] : grants_) {
        if (g.userCode == userCode) {
            g.serial = serial;
        }
    }
}

void FakeApi::denyGrant(const std::string& userCode) {
    for (auto& [code, g] : grants_) {
        if (g.userCode == userCode) {
            g.denied = true;
        }
    }
}

std::string FakeApi::offlineLicenseFile(const std::string& serial, const std::string& request,
                                        std::int64_t seconds) {
    const auto req = parseDeviceRequest(request);
    const auto it = std::find_if(licenses_.begin(), licenses_.end(),
                                 [&](const auto& l) { return l.serial == serial; });
    if (!req || it == licenses_.end()) {
        return {};
    }
    Request r;
    r.device = req->deviceId;
    r.nonce = req->nonce;
    Seat& seat = seats_[it->id][r.device];
    seat.credential = newCredential();
    const std::int64_t until = clock_.nowUnixSeconds() + (seconds > 0 ? seconds : kGrace);
    const std::string t = token(r, it->id, "VALID", &*it, 0, seconds > 0 ? until : 0);
    char expires[32];
    const std::time_t tt = static_cast<std::time_t>(until);
    std::strftime(expires, sizeof expires, "%Y-%m-%dT%H:%M:%SZ", std::gmtime(&tt));
    std::string out = "-----BEGIN AFTERGLOW LICENSE-----\nVersion: 1\nLicense: " + it->id +
                      "\nProduct: " + req->productId + "\nDevice: " + r.device +
                      "\nExpires: " + expires + "\nCredential: " + seat.credential + "\n\n";
    for (std::size_t at = 0; at < t.size(); at += 64) {
        out += t.substr(at, 64) + "\n";
    }
    return out + "-----END AFTERGLOW LICENSE-----\n";
}

} // namespace afterglow::test
