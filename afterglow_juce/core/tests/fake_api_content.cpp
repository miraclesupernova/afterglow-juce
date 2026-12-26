/// @file fake_api_content.cpp
/// The fake client API's content keys: sealed into valid tokens for the seat's credential, as
/// the server does.
#include "base64url.hpp"
#include "fake_api.hpp"

#include <vector>

extern "C" {
#include "monocypher.h"
}

namespace afterglow::test {
namespace {

const std::uint8_t* bytes(const std::string& s) {
    return reinterpret_cast<const std::uint8_t*>(s.data());
}

/// nonce, XChaCha20-Poly1305 ciphertext, tag.
std::string sealWith(const std::uint8_t* key, const std::string& ad, const std::string& plain) {
    static std::uint8_t used = 0;
    std::string out(24 + plain.size() + 16, '\0');
    out[0] = static_cast<char>(++used); // a nonce of its own, as far as a test needs
    auto* p = reinterpret_cast<std::uint8_t*>(out.data());
    afterglow_crypto_aead_lock(p + 24, p + 24 + plain.size(), key, p, bytes(ad), ad.size(),
                               bytes(plain), plain.size());
    return out;
}

} // namespace

std::string FakeApi::contentClaim(const Request& r, const std::string& sub) const {
    if (contentKeys.empty()) {
        return {};
    }
    // An activation has no licence ID yet, and its seat's credential is this answer's own; any
    // other request must show the credential, or the answer comes without keys.
    const std::string& credential = seats_.at(sub).at(r.device).credential;
    if (!r.licenseId.empty() && r.credential != credential) {
        return {};
    }
    const std::string label = "afterglow content keys v1";
    std::uint8_t key[32];
    afterglow_crypto_blake2b_keyed(key, sizeof key, bytes(credential), credential.size(),
                                   bytes(label), label.size());
    std::string plain;
    for (const auto& k : contentKeys) {
        plain.append(reinterpret_cast<const char*>(k.data()), k.size());
    }
    const std::string ad = label + "\n" + sub + "\n" + kFakeProduct + "\n" + r.device;
    return ",\"content_keys\":\"" + detail::base64urlEncode(sealWith(key, ad, plain)) + "\"";
}

std::string sealedContent(const ContentKey& key, const std::string& plain) {
    std::string head = "AFGLCT01";
    const std::string id = contentKeyId(key).substr(4);
    for (std::size_t i = 0; i < id.size(); i += 2) {
        head.push_back(static_cast<char>(std::stoi(id.substr(i, 2), nullptr, 16)));
    }
    return head + sealWith(key.data(), head, plain);
}

} // namespace afterglow::test
