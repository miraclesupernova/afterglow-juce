/// @file content.cpp
/// Sealed files and sealed keys, both XChaCha20-Poly1305 (Monocypher). The formats are the
/// server's and the afterglow CLI's: vectors/content.tsv holds the three together.
#include "afterglow/content.hpp"

#include "../../third_party/monocypher/monocypher.h"
#include "afterglow/sha256.hpp"
#include "base64url.hpp"

#include <algorithm>
#include <cstring>

namespace afterglow {
namespace {

// A sealed file: magic, the key's ID, nonce, the content encrypted, tag. The first two are
// authenticated with it.
constexpr std::string_view kFileMagic = "AFGLCT01";
constexpr std::size_t kIdSize = 8;
constexpr std::size_t kHeadSize = kFileMagic.size() + kIdSize;
constexpr std::size_t kNonceSize = 24;
constexpr std::size_t kTagSize = 16;

constexpr std::string_view kKeyIdLabel = "afterglow-content-key-v1\n";
constexpr std::string_view kClaimLabel = "afterglow content keys v1";
/// BLAKE2b's longest key.
constexpr std::size_t kMaxCredential = 64;

const std::uint8_t* bytesOf(std::string_view s) {
    return reinterpret_cast<const std::uint8_t*>(s.data());
}

std::array<std::uint8_t, kIdSize> idOf(const ContentKey& key) {
    Sha256 h;
    h.update(kKeyIdLabel);
    h.update(key.data(), key.size());
    const auto digest = h.finish();
    std::array<std::uint8_t, kIdSize> id{};
    std::copy_n(digest.begin(), id.size(), id.begin());
    return id;
}

/// nonce, ciphertext and tag at sealed, opened into plain (its size less both); false when
/// anything about it is not what was sealed.
bool unlock(const std::uint8_t* key, std::string_view ad, const std::uint8_t* sealed,
            std::size_t size, std::uint8_t* plain) {
    const std::size_t length = size - kNonceSize - kTagSize;
    const std::uint8_t* text = sealed + kNonceSize;
    return afterglow_crypto_aead_unlock(plain, text + length, key, sealed, bytesOf(ad), ad.size(),
                                        text, length) == 0;
}

} // namespace

OpenedContent openContent(const std::vector<ContentKey>& keys, const void* data, std::size_t size) {
    OpenedContent out;
    const auto* file = static_cast<const std::uint8_t*>(data);
    if (file == nullptr || size < kHeadSize + kNonceSize + kTagSize ||
        std::memcmp(file, kFileMagic.data(), kFileMagic.size()) != 0) {
        out.status = OpenedContent::Status::Damaged;
        return out;
    }
    if (keys.empty()) {
        return out; // Locked
    }
    const auto key = std::find_if(keys.begin(), keys.end(), [file](const ContentKey& k) {
        const auto id = idOf(k);
        return std::memcmp(id.data(), file + kFileMagic.size(), id.size()) == 0;
    });
    if (key == keys.end()) {
        out.status = OpenedContent::Status::NoKey;
        return out;
    }
    out.bytes.resize(size - kHeadSize - kNonceSize - kTagSize);
    std::uint8_t none = 0; // an empty vector's data() may be null
    const std::string_view head(reinterpret_cast<const char*>(file), kHeadSize);
    if (unlock(key->data(), head, file + kHeadSize, size - kHeadSize,
               out.bytes.empty() ? &none : out.bytes.data())) {
        out.status = OpenedContent::Status::Opened;
    } else {
        out.bytes.clear();
        out.status = OpenedContent::Status::Damaged;
    }
    return out;
}

std::vector<ContentKey> unsealContentKeys(std::string_view claim, std::string_view credential,
                                          std::string_view licenseId, std::string_view productId,
                                          std::string_view deviceId) {
    std::vector<ContentKey> keys;
    const auto sealed = detail::base64urlDecode(claim);
    if (!sealed || credential.empty() || credential.size() > kMaxCredential ||
        sealed->size() <= kNonceSize + kTagSize ||
        (sealed->size() - kNonceSize - kTagSize) % sizeof(ContentKey) != 0) {
        return keys;
    }
    ContentKey device{};
    afterglow_crypto_blake2b_keyed(device.data(), device.size(), bytesOf(credential),
                                   credential.size(), bytesOf(kClaimLabel), kClaimLabel.size());
    std::string ad(kClaimLabel);
    for (const auto part : {licenseId, productId, deviceId}) {
        ad.append("\n").append(part);
    }
    std::vector<std::uint8_t> plain(sealed->size() - kNonceSize - kTagSize);
    if (unlock(device.data(), ad, bytesOf(*sealed), sealed->size(), plain.data())) {
        keys.resize(plain.size() / sizeof(ContentKey));
        for (std::size_t i = 0; i < keys.size(); ++i) {
            std::copy_n(plain.data() + i * sizeof(ContentKey), sizeof(ContentKey), keys[i].data());
        }
    }
    afterglow_crypto_wipe(plain.data(), plain.size());
    afterglow_crypto_wipe(device.data(), device.size());
    return keys;
}

std::string contentKeyId(const ContentKey& key) {
    constexpr std::string_view kHex = "0123456789abcdef";
    std::string out = "cnk_";
    for (const std::uint8_t b : idOf(key)) {
        out.push_back(kHex[b >> 4]);
        out.push_back(kHex[b & 0x0F]);
    }
    return out;
}

} // namespace afterglow
