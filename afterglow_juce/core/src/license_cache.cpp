/// @file license_cache.cpp
/// Encoding and decoding the licence file's text.
#include "afterglow/license_cache.hpp"

#include <algorithm>
#include <set>

namespace afterglow {
namespace {

constexpr std::string_view kMagic = "Afterglow license cache";
constexpr std::string_view kVersion = "1";

bool printable(std::string_view s) {
    for (const char c : s) {
        if (c < 0x20 || c > 0x7E) {
            return false;
        }
    }
    return true;
}

/// A non-negative decimal of at most 18 digits (no sign, no leading zero), or nothing.
std::optional<std::int64_t> unixSeconds(std::string_view s) {
    if (s.empty() || s.size() > 18 || (s.size() > 1 && s[0] == '0')) {
        return std::nullopt;
    }
    std::int64_t v = 0;
    for (const char c : s) {
        if (c < '0' || c > '9') {
            return std::nullopt;
        }
        v = v * 10 + (c - '0');
    }
    return v;
}

} // namespace

std::optional<std::string> encodeLicenseCache(const LicenseCache& c) {
    if ((c.token.empty() && c.offlineRequest.empty() && !c.released) || !printable(c.licenseId) ||
        !printable(c.credential) || !printable(c.token) || !printable(c.offlineRequest) ||
        !printable(c.contentKeys) || !printable(c.trialToken) || c.highWater < 0 ||
        c.borrowedUntil < 0 || c.clockBehind < 0) {
        return std::nullopt;
    }
    std::string out(kMagic);
    out += "\nVersion: ";
    out += kVersion;
    out += "\n";
    auto field = [&out](std::string_view key, const std::string& value) {
        if (!value.empty()) {
            out.append(key).append(": ").append(value).append("\n");
        }
    };
    field("License", c.licenseId);
    field("Credential", c.credential);
    field("Token", c.token);
    field("High-Water", c.highWater > 0 ? std::to_string(c.highWater) : std::string());
    field("Floating", c.floating ? std::string("yes") : std::string());
    field("Borrowed-Until", c.borrowedUntil > 0 ? std::to_string(c.borrowedUntil) : std::string());
    field("Released", c.released ? std::string("yes") : std::string());
    field("Offline-Request", c.offlineRequest);
    field("Content-Keys", c.contentKeys);
    field("Clock-Behind", c.clockBehind > 0 ? std::to_string(c.clockBehind) : std::string());
    field("Trial-Token", c.trialToken);
    std::string kept;
    for (const auto& line : c.unknown) {
        if (!printable(line)) {
            return std::nullopt;
        }
        kept.append(line).append("\n");
    }
    if (out.size() + kept.size() <= kMaxLicenseCacheBytes) {
        out += kept;
    }
    return out;
}

std::optional<LicenseCache> decodeLicenseCache(std::string_view bytes) noexcept {
    try {
        if (bytes.size() > kMaxLicenseCacheBytes) {
            return std::nullopt;
        }
        LicenseCache c;
        std::set<std::string> seen;
        bool first = true;
        std::string version;
        for (std::size_t from = 0; from < bytes.size();) {
            auto nl = bytes.find('\n', from);
            if (nl == std::string_view::npos) {
                return std::nullopt; // every line ends in LF: a cut-off file is not read
            }
            auto line = bytes.substr(from, nl - from);
            from = nl + 1;
            if (!line.empty() && line.back() == '\r') {
                line.remove_suffix(1);
            }
            if (first) {
                if (line != kMagic) {
                    return std::nullopt;
                }
                first = false;
                continue;
            }
            const auto colon = line.find(": ");
            if (colon == std::string_view::npos || colon == 0 || !printable(line)) {
                return std::nullopt;
            }
            const std::string key(line.substr(0, colon));
            const std::string value(line.substr(colon + 2));
            if (!seen.insert(key).second || value.empty()) {
                return std::nullopt;
            }
            if (key == "Version") {
                version = value;
            } else if (key == "License") {
                c.licenseId = value;
            } else if (key == "Credential") {
                c.credential = value;
            } else if (key == "Token") {
                c.token = value;
            } else if (key == "High-Water") {
                const auto v = unixSeconds(value);
                if (!v) {
                    return std::nullopt;
                }
                c.highWater = *v;
            } else if (key == "Offline-Request") {
                c.offlineRequest = value;
            } else if (key == "Content-Keys") {
                c.contentKeys = value;
            } else if (key == "Trial-Token") {
                c.trialToken = value;
            } else if (key == "Floating" || key == "Released") {
                if (value != "yes") {
                    return std::nullopt;
                }
                (key == "Floating" ? c.floating : c.released) = true;
            } else if (key == "Borrowed-Until") {
                const auto v = unixSeconds(value);
                if (!v) {
                    return std::nullopt;
                }
                c.borrowedUntil = *v;
            } else if (key == "Clock-Behind") {
                const auto v = unixSeconds(value);
                if (!v) {
                    return std::nullopt;
                }
                c.clockBehind = *v;
            } else {
                c.unknown.emplace_back(line); // a newer SDK's: kept as it is
            }
        }
        if (first || version != kVersion ||
            (c.token.empty() && c.offlineRequest.empty() && !c.released)) {
            return std::nullopt;
        }
        return c;
    } catch (...) {
        return std::nullopt;
    }
}

bool newerLicenseCache(std::string_view bytes) noexcept {
    constexpr std::string_view kKey = "Version: ";
    bool first = true;
    for (std::size_t from = 0; from < bytes.size();) {
        const auto nl = std::min(bytes.find('\n', from), bytes.size());
        auto line = bytes.substr(from, nl - from);
        from = nl + 1;
        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
        }
        if (first && line != kMagic) {
            return false;
        }
        first = false;
        if (line.substr(0, kKey.size()) == kKey) {
            const auto version = line.substr(kKey.size());
            return version != kVersion && version != "0" && !version.empty() &&
                   version.front() != '0' &&
                   std::all_of(version.begin(), version.end(),
                               [](char c) { return c >= '0' && c <= '9'; });
        }
    }
    return false;
}

} // namespace afterglow
