/// @file coverage.cpp
/// Entitlement and release coverage checks on a token's claims, matching the server's rule
/// (its coverage check and its version parser) case for case
/// (vectors/coverage.tsv).
#include "afterglow/coverage.hpp"

#include "afterglow/schedule.hpp"

#include <algorithm>
#include <array>
#include <utility>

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

/// version with ".0" for each of the minor and patch its numbers leave out, written into
/// buffer; version itself when it has all three, isn't numbers and dots, or doesn't fit.
/// No allocation: coversBuild() may run on the audio thread.
std::string_view padded(std::string_view version, std::array<char, 64>& buffer) noexcept {
    const auto dash = version.find('-');
    const std::string_view core = version.substr(0, dash);
    if (core.empty() || core.front() == '.' || core.back() == '.') {
        return version;
    }
    std::size_t dots = 0;
    for (const char c : core) {
        if (c == '.') {
            ++dots;
        } else if (c < '0' || c > '9') {
            return version;
        }
    }
    const std::string_view zeros = dots == 0 ? ".0.0" : ".0";
    if (dots >= 2 || version.size() + zeros.size() > buffer.size()) {
        return version;
    }
    std::size_t at = 0;
    for (const std::string_view part : {core, zeros, version.substr(core.size())}) {
        for (const char c : part) {
            buffer[at++] = c;
        }
    }
    return {buffer.data(), at};
}

} // namespace

std::string wholeVersion(std::string_view version) {
    std::array<char, 64> buffer{};
    return std::string(padded(version, buffer));
}

bool detail::listsEntitlement(const Claims& claims, std::string_view code) noexcept {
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

namespace {

/// The end code has of its own in entUntil: nothing when it has none, 0 (long past) when the
/// entry is malformed.
std::optional<std::int64_t> ownEnd(std::string_view entUntil, std::string_view code) noexcept {
    bool more = true;
    while (more) {
        std::string_view at = next(entUntil, ' ', more);
        bool hasTime = false;
        if (next(at, '=', hasTime) != code) {
            continue;
        }
        if (!hasTime || at.empty() || at.size() > 12 || !digits(at)) {
            return 0;
        }
        std::int64_t end = 0;
        for (const char c : at) {
            end = end * 10 + (c - '0');
        }
        return end;
    }
    return std::nullopt;
}

} // namespace

bool hasEntitlement(const Claims& claims, std::string_view code,
                    std::int64_t nowUnixSeconds) noexcept {
    if (!claims.valid || code.empty()) {
        return false;
    }
    const auto end = ownEnd(claims.entUntil, code);
    return end ? nowUnixSeconds < *end : detail::listsEntitlement(claims, code);
}

std::int64_t settleEntitlements(Claims& claims, std::int64_t nowUnixSeconds) {
    std::int64_t nextEnd = kNever;
    std::string settled;
    const auto keep = [&](std::string_view code) {
        if (!settled.empty()) {
            settled += ' ';
        }
        settled += code;
    };
    std::string_view rest = claims.ent;
    bool more = !rest.empty();
    while (more) {
        const auto code = next(rest, ' ', more);
        if (!ownEnd(claims.entUntil, code)) {
            keep(code);
        }
    }
    rest = claims.entUntil;
    more = !rest.empty();
    while (more) {
        std::string_view entry = next(rest, ' ', more);
        bool hasTime = false;
        const auto code = next(entry, '=', hasTime);
        const auto end = ownEnd(claims.entUntil, code);
        if (!code.empty() && end && nowUnixSeconds < *end) {
            keep(code);
            nextEnd = std::min(nextEnd, *end);
        }
    }
    claims.ent = std::move(settled);
    return nextEnd;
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
    std::array<char, 64> buffer{};
    const auto major = versionMajor(padded(version, buffer));
    return major && *major <= claims.maxMajor;
}

} // namespace afterglow
