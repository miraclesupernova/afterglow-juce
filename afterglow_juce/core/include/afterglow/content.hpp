/// @file content.hpp
/// Content only a licence unlocks: files the seller encrypts at build time with
/// `afterglow content seal`, and the keys that open them, which arrive inside the signed token
/// of a valid answer, sealed to this device. Pure, no IO; never on the audio thread (it
/// allocates, and decrypts the whole file).
///
/// What it is worth: a build whose licence check was patched out has no key, so its content
/// stays closed. A customer with a valid licence can still copy the key or the opened content
/// out of memory, and one such copy opens the content for everyone.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace afterglow {

/// A product's content key.
using ContentKey = std::array<std::uint8_t, 32>;

/// What opening a sealed file gave.
struct OpenedContent {
    enum class Status {
        Opened,  ///< bytes holds the content.
        Locked,  ///< No key yet: no licence in use, or it hasn't been read. Try again later.
        NoKey,   ///< The licence brings keys, but not this file's: it was sealed with a key of
                 ///< the other mode or product, one withdrawn, or one trials don't get.
        Damaged, ///< Not a sealed file, or not as it was sealed.
    };
    Status status = Status::Locked;
    std::vector<std::uint8_t> bytes; ///< Empty unless Opened.

    explicit operator bool() const noexcept { return status == Status::Opened; }
};

/// Opens the sealed file at data with whichever of keys sealed it. Never throws for bad
/// input; only for want of memory.
OpenedContent openContent(const std::vector<ContentKey>& keys, const void* data, std::size_t size);

/// The keys in a token's content_keys claim, for the device that holds credential. Empty when
/// the claim is empty or was sealed for another credential, licence, product or device.
std::vector<ContentKey> unsealContentKeys(std::string_view claim, std::string_view credential,
                                          std::string_view licenseId, std::string_view productId,
                                          std::string_view deviceId);

/// A key's ID, "cnk_..." as the console and `afterglow content seal` show it: safe to log.
std::string contentKeyId(const ContentKey& key);

} // namespace afterglow
