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
constexpr std::string_view kFirmwareDefault = "03000200-0400-0500-0006-000700080009";

bool isHex(char c) {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F');
}

bool isSpace(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f';
}

/// Rules 2 and 3: the canonical machine ID, or nothing.
std::optional<std::string> canonical(std::string_view raw) {
    while (!raw.empty() && isSpace(raw.front())) {
        raw.remove_prefix(1);
    }
    while (!raw.empty() && isSpace(raw.back())) {
        raw.remove_suffix(1);
    }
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

} // namespace

std::optional<std::string> deviceId(std::string_view accountId, std::string_view platformName,
                                    std::string_view machineId) noexcept {
    try {
        const auto id = canonical(machineId);
        const bool knownPlatform = platformName == platform::kMacOS ||
                                   platformName == platform::kWindows ||
                                   platformName == platform::kLinux;
        if (!id || !validAccount(accountId) || !knownPlatform) {
            return std::nullopt;
        }
        std::string input(kTag);
        input.append("\n").append(accountId).append("\n").append(platformName).append("\n");
        input.append(*id);
        std::uint8_t hash[64];
        afterglow_crypto_sha512(hash, reinterpret_cast<const std::uint8_t*>(input.data()),
                                input.size());
        static constexpr char kDigits[] = "0123456789abcdef";
        std::string out = "agd1_";
        for (int i = 0; i < 16; ++i) {
            out.push_back(kDigits[hash[i] >> 4]);
            out.push_back(kDigits[hash[i] & 0x0F]);
        }
        return out;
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
