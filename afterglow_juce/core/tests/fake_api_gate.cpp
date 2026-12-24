/// @file fake_api_gate.cpp
/// What the fake client API checks before a route runs, in the server's order: the publishable
/// key, a suspended account, the body's shape, then the rate limit.
#include "fake_api.hpp"
#include "json.hpp"

#include <algorithm>
#include <string>
#include <string_view>

namespace afterglow::test {
namespace {

/// The trusted keys member, as the server takes it: absent, or 1 to 8 strings of 1 to 64
/// characters. The SDK trims its list to fit, so anything else here is a bug worth a 422.
bool keysAccepted(const detail::JsonValue& doc) {
    const auto* keys = doc.member("keys");
    if (keys == nullptr) {
        return true;
    }
    if (keys->type != detail::JsonValue::Type::Array || keys->items.empty() ||
        keys->items.size() > 8) {
        return false;
    }
    return std::all_of(keys->items.begin(), keys->items.end(), [](const auto& k) {
        return k.type == detail::JsonValue::Type::String && !k.text.empty() && k.text.size() <= 64;
    });
}

bool endsWith(std::string_view text, std::string_view suffix) {
    return text.size() >= suffix.size() &&
           text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

/// The routes a suspended account's plugins still reach: the ones that keep a licence already
/// sold working.
bool keepsSoldLicenceWorking(std::string_view path) {
    for (const std::string_view action :
         {"/validate", "/leases", "/borrow", "/release", "/deactivate", "/device_grants/cancel"}) {
        if (endsWith(path, action)) {
            return true;
        }
    }
    return false;
}

/// The key's own refusal, or nothing for the key this server gave its build. A key of another
/// mode, or one it never issued, is as unknown as a revoked one; a secret or restricted key is
/// a key of the wrong kind.
std::optional<HttpResponse> keyRefusal(const HttpRequest& http, bool revoked) {
    const auto header = http.headers.find("Authorization");
    const std::string_view scheme = "Bearer ";
    if (header == http.headers.end() || header->second.size() <= scheme.size() ||
        header->second.compare(0, scheme.size(), scheme) != 0) {
        return apiError(401, "MISSING_CREDENTIALS");
    }
    const std::string key = header->second.substr(scheme.size());
    if (key.compare(0, 5, "agsk_") == 0 || key.compare(0, 5, "agrk_") == 0) {
        return apiError(403, "API_KEY_KIND_NOT_ALLOWED");
    }
    if (key != kFakeKey || revoked) {
        return apiError(401, "INVALID_API_KEY");
    }
    return std::nullopt;
}

} // namespace

HttpResponse apiError(int status, const std::string& code) {
    return {status, R"({"error":{"type":"auth","code":")" + code + R"(","message":"no"}})"};
}

bool plainAddress(const std::string& text) {
    const auto at = text.find('@');
    if (at == 0 || at == std::string::npos || at + 1 == text.size() || text.size() > 254 ||
        text.find('@', at + 1) != std::string::npos) {
        return false;
    }
    // Dots separate the parts of a name: none first, last or doubled, on either side.
    if (text.find("..") != std::string::npos || text.front() == '.' || text.back() == '.' ||
        text[at - 1] == '.' || text[at + 1] == '.') {
        return false;
    }
    return std::all_of(text.begin(), text.end(), [](char c) {
        const auto u = static_cast<unsigned char>(c);
        return u > 0x20 && u != 0x7F &&
               std::string_view(",;:<>()[]\\\"").find(c) == std::string_view::npos;
    });
}

std::optional<HttpResponse> FakeApi::gate(const HttpRequest& http,
                                          const detail::JsonValue* doc) const {
    if (auto refusal = keyRefusal(http, keyRevoked)) {
        return refusal;
    }
    if (unavailable || (suspended && !keepsSoldLicenceWorking(http.path))) {
        return apiError(503, "UNAVAILABLE");
    }
    if (doc == nullptr || http.method != "POST" || !keysAccepted(*doc)) {
        return apiError(422, "INVALID_REQUEST");
    }
    if (rateLimited) {
        return apiError(429, "RATE_LIMITED");
    }
    if (refuseWith) {
        return apiError(refuseWith->status, refuseWith->code);
    }
    const std::string product = doc->stringMember("product_id").value_or("");
    if (product.compare(0, 4, "prd_") != 0) {
        return apiError(422, "INVALID_PRODUCT_ID");
    }
    if (product != kFakeProduct) {
        return apiError(400, "INVALID_REQUEST"); // the tests' server sells one product
    }
    const std::string device = doc->stringMember("device_id").value_or("");
    if (device.size() < 6 || device.size() > 80) {
        return apiError(422, "INVALID_DEVICE");
    }
    if (const auto nonce = doc->stringMember("nonce");
        nonce && (nonce->size() < 16 || nonce->size() > 64)) {
        return apiError(422, "INVALID_NONCE");
    }
    return std::nullopt;
}

} // namespace afterglow::test
