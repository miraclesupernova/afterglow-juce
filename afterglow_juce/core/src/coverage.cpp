/// @file coverage.cpp
/// Entitlement and release coverage checks on a token's claims, matching the server's rule
/// (its coverage check and its version parser) case for case
/// (vectors/coverage.tsv).
#include "afterglow/coverage.hpp"

namespace afterglow {
namespace {

bool digits(std::string_view s) noexcept {
    for (const char c : s) {
        if (c < '0' || c > '9') {
            return false;
        }
    }
    return true;
}

/// A version number: digits, no leading zero, at most nine of them (999999999).
std::optional<std::int64_t> versionNumber(std::string_view s) noexcept {
    if (s.empty() || s.size() > 9 || (s.size() > 1 && s[0] == '0') || !digits(s)) {
        return std::nullopt;
    }
    std::int64_t n = 0;
    for (const char c : s) {
        n = n * 10 + (c - '0');
    }
    return n;
}

/// A pre-release identifier: alphanumerics and hyphens; a numeric one has no leading zero.
bool preIdentifier(std::string_view s) noexcept {
    if (s.empty()) {
        return false;
    }
    for (const char c : s) {
        const bool alnum =
            (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        if (!alnum && c != '-') {
            return false;
        }
    }
    return !digits(s) || s.size() == 1 || s[0] != '0';
}

/// Splits off s's text up to the first sep (all of s when there is none).
std::string_view next(std::string_view& s, char sep, bool& found) noexcept {
    const auto at = s.find(sep);
    found = at != std::string_view::npos;
    const auto head = s.substr(0, at);
    s = found ? s.substr(at + 1) : std::string_view();
    return head;
}

} // namespace

bool hasEntitlement(const Claims& claims, std::string_view code) noexcept {
    if (!claims.valid || code.empty()) {
        return false;
    }
    std::string_view rest = claims.ent;
    bool more = true;
    while (more) {
        if (next(rest, ' ', more) == code) {
            return true;
        }
    }
    return false;
}

std::optional<std::int64_t> versionMajor(std::string_view version) noexcept {
    if (version.size() < 5 || version.size() > 64 || version.find('+') != std::string_view::npos) {
        return std::nullopt;
    }
    bool hasPre = false;
    std::string_view pre = version;
    std::string_view core = next(pre, '-', hasPre);
    std::optional<std::int64_t> major;
    bool more = true;
    for (int part = 0; part < 3; ++part) {
        if (!more) {
            return std::nullopt; // fewer than three numbers
        }
        const auto n = versionNumber(next(core, '.', more));
        if (!n) {
            return std::nullopt;
        }
        if (part == 0) {
            major = n;
        }
    }
    if (more) {
        return std::nullopt; // more than three
    }
    if (hasPre) {
        bool another = true;
        while (another) {
            if (!preIdentifier(next(pre, '.', another))) {
                return std::nullopt;
            }
        }
    }
    return major;
}

bool coversBuild(const Claims& claims, std::string_view version,
                 std::int64_t releaseDateUnix) noexcept {
    if (claims.updatesUntil != 0 && releaseDateUnix > claims.updatesUntil) {
        return false;
    }
    if (claims.maxMajor == 0) {
        return true;
    }
    const auto major = versionMajor(version);
    return major && *major <= claims.maxMajor;
}

} // namespace afterglow
