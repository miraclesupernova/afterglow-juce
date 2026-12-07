/// @file fingerprint.cpp
/// Fingerprint spec v1: canonical machine ID, placeholder refusal, SHA-512 derivation.
#include "afterglow/fingerprint.hpp"

#include <cstdint>

extern "C" {
#include "../../third_party/monocypher/monocypher-ed25519.h"
}

namespace afterglow {
namespace {

constexpr std::string_view kTag = "afterglow-device-v1";
constexpr std::string_view kSellerTag = "afterglow-device-seller-v1";
constexpr std::string_view kNameTag = "afterglow-device-name-v1";
constexpr std::string_view kFirmwareDefault = "03000200-0400-0500-0006-000700080009";

bool isHex(char c) {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F');
}

bool isSpace(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f';
}

/// ASCII whitespace trimmed from both ends.
std::string_view trimmed(std::string_view s) {
    while (!s.empty() && isSpace(s.front())) {
        s.remove_prefix(1);
    }
    while (!s.empty() && isSpace(s.back())) {
        s.remove_suffix(1);
    }
    return s;
}

/// Rules 2 and 3: the canonical machine ID, or nothing.
std::optional<std::string> canonical(std::string_view raw) {
    raw = trimmed(raw);
    if (raw.size() >= 2 && raw.front() == '{' && raw.back() == '}') {
        raw = raw.substr(1, raw.size() - 2);
    }
    if (raw.size() < 16 || raw.size() > 128) {
        return std::nullopt;
    }
    std::string s(raw);
    std::size_t hexDigits = 0;
    bool allSame = true;
    char first = 0;
    for (char& c : s) {
        if (c >= 'a' && c <= 'z') {
            c = static_cast<char>(c - 'a' + 'A');
        }
        if (c == '-') {
            continue;
        }
        if (!isHex(c)) {
            return std::nullopt;
        }
        first = hexDigits == 0 ? c : first;
        allSame = allSame && c == first;
        ++hexDigits;
    }
    if (hexDigits < 16 || allSame || s == kFirmwareDefault) {
        return std::nullopt;
    }
    return s;
}

/// Every byte is ASCII from lowest to '~'.
bool printable(std::string_view s, char lowest) {
    for (const char c : s) {
        if (c < lowest || c > '~') {
            return false;
        }
    }
    return true;
}

bool validAccount(std::string_view a) {
    if (a.size() < 5 || a.size() > 64 || a.substr(0, 4) != "acc_") {
        return false;
    }
    for (const char c : a.substr(4)) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z'))) {
            return false;
        }
    }
    return true;
}

bool knownPlatform(std::string_view p) {
    return p == platform::kMacOS || p == platform::kWindows || p == platform::kLinux;
}

/// prefix and the lowercase hex of the first 16 bytes of SHA-512(tag, account, platform, id).
std::optional<std::string> derived(std::string_view prefix, std::string_view tag,
                                   std::string_view accountId, std::string_view platformName,
                                   std::string_view id) {
    if (!validAccount(accountId) || !knownPlatform(platformName)) {
        return std::nullopt;
    }
    std::string input(tag);
    input.append("\n").append(accountId).append("\n").append(platformName).append("\n");
    input.append(id);
    std::uint8_t hash[64];
    afterglow_crypto_sha512(hash, reinterpret_cast<const std::uint8_t*>(input.data()),
                            input.size());
    static constexpr char kDigits[] = "0123456789abcdef";
    std::string out(prefix);
    for (int i = 0; i < 16; ++i) {
        out.push_back(kDigits[hash[i] >> 4]);
        out.push_back(kDigits[hash[i] & 0x0F]);
    }
    return out;
}

} // namespace

std::optional<std::string> deviceId(std::string_view accountId, std::string_view platformName,
                                    std::string_view machineId) noexcept {
    try {
        const auto id = canonical(machineId);
        return id ? derived("agd1_", kTag, accountId, platformName, *id) : std::nullopt;
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<std::string> sellerDeviceId(std::string_view accountId, std::string_view platformName,
                                          std::string_view sellerId) noexcept {
    try {
        const std::string_view id = trimmed(sellerId);
        if (id.size() < 16 || id.size() > 256 || !printable(id, ' ') ||
            id.find_first_not_of(id.front()) == std::string_view::npos) {
            return std::nullopt;
        }
        return derived("agp1_", kSellerTag, accountId, platformName, id);
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<std::string> nameDeviceId(std::string_view accountId, std::string_view platformName,
                                        std::string_view computerName) noexcept {
    try {
        const std::string_view whole = trimmed(computerName);
        std::string name(whole.substr(0, whole.find('.')));
        for (char& c : name) {
            if (c >= 'A' && c <= 'Z') {
                c = static_cast<char>(c - 'A' + 'a');
            }
        }
        if (name.empty() || name.size() > 63 || !printable(name, '!') || name == "localhost") {
            return std::nullopt;
        }
        return derived("agn1_", kNameTag, accountId, platformName, name);
    } catch (...) {
        return std::nullopt;
    }
}

std::string_view machineIdSource(std::string_view platformName) noexcept {
    if (platformName == platform::kMacOS) {
        return "IOPlatformUUID";
    }
    if (platformName == platform::kWindows) {
        return "MachineGuid";
    }
    if (platformName == platform::kLinux) {
        return "/etc/machine-id";
    }
    return {};
}

} // namespace afterglow
