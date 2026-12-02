// The fake API's device grants: codes to show, polls while waiting, and the
// activation an approval brings at the poll, once.
#include "fake_api.hpp"
#include "json.hpp"

#include <algorithm>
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

} // namespace afterglow::test
