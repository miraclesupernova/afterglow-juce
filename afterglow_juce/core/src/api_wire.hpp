/// @file api_wire.hpp
/// The client API's wire format, shared by the client's calls (api_client.cpp, and the device
/// grant's in api_grant.cpp): bodies, ID shapes and how an answer's status reads.
#pragma once

#include "afterglow/api_client.hpp"
#include "afterglow/outcome.hpp"
#include "json.hpp"
#include "utf8.hpp"

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace afterglow::wire {

/// The largest answer body read: the API's are under 8 KiB.
constexpr std::size_t kMaxAnswerBytes = std::size_t{64} * 1024;

/// The nonce's random bytes: 32, so 43 base64url characters (the API takes 16 to 64).
constexpr std::size_t kNonceBytes = 32;

/// A page the plugin may open in the browser: http(s) only, with a host, and only the characters
/// an address is made of (RFC 3986), "%" before two hex digits. "$" is one of them and is
/// refused all the same: it is the one a shell acts on inside double quotes, where some
/// programs that open addresses put them, and the API never sends it. Quotes, backquotes and
/// backslashes are not address characters at all.
inline bool pageShaped(std::string_view u) {
    const std::size_t host = u.substr(0, 8) == "https://" ? 8 : u.substr(0, 7) == "http://" ? 7 : 0;
    if (host == 0 || u.size() <= host || u.size() > 2048 ||
        std::string_view("/?#:@").find(u[host]) != std::string_view::npos) {
        return false;
    }
    const auto hex = [&u](std::size_t i) {
        return i < u.size() && ((u[i] >= '0' && u[i] <= '9') || (u[i] >= 'a' && u[i] <= 'f') ||
                                (u[i] >= 'A' && u[i] <= 'F'));
    };
    for (std::size_t i = 0; i < u.size(); ++i) {
        const char c = u[i];
        const bool plain =
            (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            std::string_view("-._~:/?#[]@!&'()*+,;=").find(c) != std::string_view::npos;
        if (!plain && !(c == '%' && hex(i + 1) && hex(i + 2))) {
            return false;
        }
    }
    return true;
}

// The server makes these values up, and may write them differently one day: longer, or in other
// letters. The plugin only keeps them and sends them back, so they are held to what a request, the
// licence file and the screen can carry, not to how they look today. The API's description gives
// the same lengths (maxLength), and the server is tested to stay within them.

/// The longest ID taken, prefix and all.
constexpr std::size_t kMaxIdBytes = 128;
/// The longest device credential or device code.
constexpr std::size_t kMaxSecretBytes = 256;
/// The longest user code: what the window has room for on one line.
constexpr std::size_t kMaxUserCodeBytes = 16;

/// 1 to most visible ASCII characters, no spaces: nothing that could end a header, a line of the
/// licence file or the words around it.
inline bool visible(std::string_view s, std::size_t most) {
    return !s.empty() && s.size() <= most &&
           std::all_of(s.begin(), s.end(), [](char c) { return c > 0x20 && c < 0x7F; });
}

/// prefix, then letters, digits, "_" and "-": nothing that could change a request's path.
inline bool idShaped(std::string_view id, std::string_view prefix) {
    return id.size() > prefix.size() && id.size() <= kMaxIdBytes &&
           id.substr(0, prefix.size()) == prefix && std::all_of(id.begin(), id.end(), [](char c) {
               return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                      c == '_' || c == '-';
           });
}

inline bool licenseIdShaped(std::string_view id) {
    return idShaped(id, "lic_");
}

/// A device credential, or the device code of an activation by account.
inline bool secretShaped(std::string_view s) {
    return visible(s, kMaxSecretBytes);
}

inline std::string member(std::string_view key, std::string_view value) {
    return detail::jsonQuote(key) + ":" + detail::jsonQuote(value);
}

/// The longest device field sent, in bytes: the API takes 256 and keeps 64 characters.
constexpr std::size_t kMaxDeviceField = 200;

/// The "device" member for d, or nothing when d is empty (older APIs ignore it too).
inline std::string deviceMember(const DeviceDetails& d) {
    if (d.empty()) {
        return {};
    }
    std::string inner;
    for (const auto& [key, value] : {std::pair<const char*, const std::string*>{"name", &d.name},
                                     {"os", &d.os},
                                     {"host", &d.host},
                                     {"format", &d.format},
                                     {"plugin_version", &d.pluginVersion}}) {
        if (!value->empty()) {
            inner += (inner.empty() ? "" : ",") + member(key, utf8::cut(*value, kMaxDeviceField));
        }
    }
    return "\"device\":{" + inner + "}";
}

/// members with the device's member appended, when there is one.
inline std::string withDevice(std::string members, const DeviceDetails& d) {
    const std::string device = deviceMember(d);
    if (device.empty()) {
        return members;
    }
    return members.empty() ? device : members + "," + device;
}

/// The most key IDs sent, and the longest: the API takes 8 of at most 64 characters each.
constexpr std::size_t kMaxTrustedKeys = 8;
constexpr std::size_t kMaxKeyIdBytes = 64;

/// The "keys" member: the IDs of the signing keys this build trusts, so the console can show
/// how many computers would still validate after a switch. In config order, each
/// once, at most kMaxTrustedKeys; an empty or over-long ID is left out rather than refused,
/// since the server would refuse the whole request. Nothing when no ID is left.
inline std::string keysMember(const std::vector<PublicKey>& keys) {
    std::vector<std::string_view> ids;
    for (const auto& k : keys) {
        const std::string_view id = k.id;
        if (ids.size() == kMaxTrustedKeys) {
            break;
        }
        if (!id.empty() && id.size() <= kMaxKeyIdBytes &&
            std::find(ids.begin(), ids.end(), id) == ids.end()) {
            ids.push_back(id);
        }
    }
    if (ids.empty()) {
        return {};
    }
    std::string out = "\"keys\":[";
    for (std::size_t i = 0; i < ids.size(); ++i) {
        out += (i == 0 ? "" : ",") + detail::jsonQuote(ids[i]);
    }
    return out + "]";
}

/// members with the trusted keys' member appended, when there is one.
inline std::string withKeys(std::string members, const std::vector<PublicKey>& keys) {
    const std::string k = keysMember(keys);
    if (k.empty()) {
        return members;
    }
    return members.empty() ? k : members + "," + k;
}

inline Answer unreachable(int status) {
    Answer a;
    a.kind = Answer::Kind::Unreachable;
    a.status = status;
    return a;
}

/// "YYYY-MM-DDTHH:MM:SSZ" (RFC 3339 in UTC, whole seconds, as the API writes times) as Unix
/// seconds, or 0 for anything else.
inline std::int64_t utcSeconds(std::string_view s) noexcept {
    if (s.size() != 20 || s[4] != '-' || s[7] != '-' || s[10] != 'T' || s[13] != ':' ||
        s[16] != ':' || s[19] != 'Z') {
        return 0;
    }
    std::int64_t f[6] = {};
    const std::size_t at[6] = {0, 5, 8, 11, 14, 17};
    const std::size_t len[6] = {4, 2, 2, 2, 2, 2};
    for (int i = 0; i < 6; ++i) {
        for (std::size_t k = 0; k < len[i]; ++k) {
            const char c = s[at[i] + k];
            if (c < '0' || c > '9') {
                return 0;
            }
            f[i] = f[i] * 10 + (c - '0');
        }
    }
    const std::int64_t y0 = f[0];
    const std::int64_t m = f[1];
    const std::int64_t d = f[2];
    const std::int64_t h = f[3];
    const std::int64_t mi = f[4];
    const std::int64_t sec = f[5];
    if (y0 < 1970 || m < 1 || m > 12 || d < 1 || d > 31 || h > 23 || mi > 59 || sec > 59) {
        return 0;
    }
    // Days from the civil date (Howard Hinnant's algorithm), March-based years.
    const std::int64_t y = m <= 2 ? y0 - 1 : y0;
    const std::int64_t era = y / 400;
    const std::int64_t yoe = y - era * 400;
    const std::int64_t doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
    const std::int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    const std::int64_t days = era * 146097 + doe - 719468;
    return days * 86'400 + h * 3600 + mi * 60 + sec;
}

/// An error code as the API writes them: capitals, digits and underscores, at most 64. Anything
/// else in its place is not shown or acted on.
inline bool errorCodeShaped(std::string_view c) {
    return !c.empty() && c.size() <= 64 && std::all_of(c.begin(), c.end(), [](char ch) {
        return (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_';
    });
}

/// A 4xx: the error's code, from {"error":{"code":"..."}} when the body has one, and when it
/// says when a limit resets (meta.resets_at), that too.
inline Answer refused(const HttpResponse& r) {
    Answer a;
    a.kind = Answer::Kind::Refused;
    a.status = r.status;
    if (const auto doc =
            r.body.size() <= kMaxAnswerBytes ? detail::parseJson(r.body) : std::nullopt) {
        if (const auto* error = doc->member("error")) {
            a.errorCode = error->stringMember("code").value_or("");
            if (!errorCodeShaped(a.errorCode)) {
                a.errorCode.clear();
            }
            if (const auto* meta = error->member("meta")) {
                a.resetsAtUnix = utcSeconds(meta->stringMember("resets_at").value_or(""));
            }
        }
    }
    return a;
}

/// The installer an object describes (file_name, size, sha256, and its id unless id is given),
/// or nothing when any part is missing or is not installerShaped(). In api_updates.cpp.
std::optional<Installer> readInstaller(const detail::JsonValue& o, std::string_view id = {});

/// Error codes with which the server refuses the build itself, whatever it asked: its
/// publishable key is revoked or not this server's (a key of the other mode among them), is
/// not a publishable key, or was not sent; or the build is too old for it. No verdict on the
/// licence, and no request from this build will fare better.
inline bool refusesBuild(std::string_view code) {
    return code == outcome::kUpgradeRequired || code == "INVALID_API_KEY" ||
           code == "API_KEY_KIND_NOT_ALLOWED" || code == "MISSING_CREDENTIALS";
}

/// Statuses that say nothing about the request itself: try again later.
inline bool transient(int status) {
    return status == 0 || status == 408 || status == 429 || status >= 500 || status < 100;
}

/// The longest wait taken from a Retry-After header, in seconds; schedule.cpp shortens it further.
constexpr std::int64_t kMaxRetryAfterSeconds = std::int64_t{24} * 60 * 60;

/// A Retry-After header's whole seconds, at most kMaxRetryAfterSeconds. 0 for anything else, a
/// date too: this computer's clock may be wrong.
inline std::int64_t retryAfterSeconds(std::string_view value) noexcept {
    std::int64_t seconds = 0;
    for (const char c : value) {
        if (c < '0' || c > '9') {
            return 0;
        }
        seconds = std::min(seconds * 10 + (c - '0'), kMaxRetryAfterSeconds);
    }
    return seconds;
}

/// An answer that is no success: Refused with the error's code for a 4xx about the request,
/// Unreachable for one that says nothing about it or about the licence: a transient() status,
/// or the server refusing the build itself (refusesBuild()). An Unreachable answer keeps the
/// code the server gave, which says why: a 429 is RATE_LIMITED even from a proxy that sent no
/// body of the API's.
inline Answer failure(const HttpResponse& r) {
    Answer a = refused(r);
    a.retryAfterSeconds = retryAfterSeconds(r.retryAfter);
    // The API gives every error a code: a 4xx without one is a page from something in between.
    if (transient(r.status) || refusesBuild(a.errorCode) || a.errorCode.empty()) {
        a.kind = Answer::Kind::Unreachable;
        a.resetsAtUnix = 0;
        if (r.status == 429) {
            a.errorCode = "RATE_LIMITED";
        }
    }
    return a;
}

/// Whether an answer without a token, to a call the plugin makes by itself, says that this build
/// can't have its licence checked: any 4xx with a code of the API's, one this SDK has never heard
/// of too, or a token that didn't verify. Never an answer that may be nobody's or may pass: none at
/// all, a page from something in between (no code), a 408, a 429, a 5xx.
inline bool stopsChecks(const Answer& a) {
    return !a.errorCode.empty() && !transient(a.status);
}

} // namespace afterglow::wire
