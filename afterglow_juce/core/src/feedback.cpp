/// @file feedback.cpp
/// The feedback request and the reading of its answer.
#include "afterglow/feedback.hpp"

#include "afterglow/version.hpp"
#include "api_wire.hpp"
#include "utf8.hpp"

#include <array>
#include <cstdint>
#include <utility>

namespace afterglow {
namespace {

/// The most characters the server takes in each field about the computer.
constexpr std::size_t kMaxContext = 100;
constexpr std::string_view kReplacement = "\xEF\xBF\xBD"; // U+FFFD

/// The length of the well-formed character s starts with, or 0.
std::size_t characterLength(std::string_view s) {
    for (std::size_t n = 1; n <= 4 && n <= s.size(); ++n) {
        if (utf8::valid(s.substr(0, n))) {
            return n;
        }
    }
    return 0;
}

/// The code point of one well-formed character.
char32_t codePoint(std::string_view c) {
    const auto lead = static_cast<unsigned char>(c[0]);
    char32_t out = c.size() == 1   ? lead
                   : c.size() == 2 ? lead & 0x1FU
                   : c.size() == 3 ? lead & 0x0FU
                                   : lead & 0x07U;
    for (std::size_t i = 1; i < c.size(); ++i) {
        out = (out << 6) | (static_cast<unsigned char>(c[i]) & 0x3FU);
    }
    return out;
}

/// Control characters, and the bidi controls, which could reorder the words around them.
bool hidden(char32_t c) {
    return c < 0x20 || (c >= 0x7F && c < 0xA0) || c == 0x061C || c == 0x200E || c == 0x200F ||
           (c >= 0x202A && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069);
}

bool space(char32_t c) {
    return (c >= 0x09 && c <= 0x0D) || c == 0x20 || c == 0x85 || c == 0xA0 || c == 0x1680 ||
           (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 || c == 0x202F ||
           c == 0x205F || c == 0x3000;
}

/// Calls each with every character of s, and its code point.
template <typename Each> void forEachCharacter(std::string_view s, Each each) {
    while (!s.empty()) {
        const std::size_t n = characterLength(s);
        each(n == 0 ? kReplacement : s.substr(0, n),
             n == 0 ? char32_t{0xFFFD} : codePoint(s.substr(0, n)));
        s.remove_prefix(n == 0 ? 1 : n);
    }
}

/// A field about the computer: one line, runs of space made one, at most kMaxContext.
std::string cleanLine(std::string_view s) {
    std::string out;
    std::size_t count = 0;
    bool gap = false;
    forEachCharacter(s, [&](std::string_view c, char32_t code) {
        if (space(code) || hidden(code)) {
            gap = !out.empty();
            return;
        }
        if (count + (gap ? 2 : 1) > kMaxContext) {
            count = kMaxContext; // full: nothing after it either
            return;
        }
        count += gap ? 2 : 1;
        out += (gap ? " " : "");
        out += c;
        gap = false;
    });
    return out;
}

std::string body(const ApiConfig& config, const Feedback& f) {
    using wire::member;
    std::string context;
    const std::array<std::pair<const char*, const std::string*>, 4> parts = {
        {{"app_version", &f.from.pluginVersion},
         {"format", &f.from.format},
         {"host", &f.from.host},
         {"os", &f.from.os}}};
    for (const auto& [key, value] : parts) {
        if (const std::string line = cleanLine(*value); !line.empty()) {
            context += (context.empty() ? "" : ",") + member(key, line);
        }
    }
    return "{" + member("submission_id", f.submissionId) + "," +
           member("product_id", config.productId) + "," +
           member("kind", f.kind == FeedbackKind::Bug ? "bug" : "idea") + "," +
           member("message", f.message) + (f.email.empty() ? "" : "," + member("email", f.email)) +
           (context.empty() ? "" : ",\"context\":{" + context + "}") + "}";
}

FeedbackAnswer::Kind refusal(int status, const std::string& code) {
    using Kind = FeedbackAnswer::Kind;
    if (status == 429) {
        return Kind::Limited;
    }
    if (status == 408 || code.empty()) {
        return Kind::NoAnswer; // a proxy's or a firewall's page: the API always gives a code
    }
    if (status == 409 && code == "FEEDBACK_ID_REUSED") {
        return Kind::IdReused;
    }
    if (code == "INVALID_EMAIL") {
        return Kind::BadEmail;
    }
    return code == "INVALID_FEEDBACK_MESSAGE" ? Kind::BadMessage : Kind::Unavailable;
}

} // namespace

std::string cleanFeedbackText(std::string_view typed) {
    std::string out;
    std::size_t end = 0; // after the last character that isn't space
    bool afterCr = false;
    forEachCharacter(typed, [&](std::string_view c, char32_t code) {
        const bool lineEnd =
            code == '\r' || code == 0x2028 || code == 0x2029 || (code == '\n' && !afterCr);
        const bool wasCr = std::exchange(afterCr, code == '\r');
        if (lineEnd) {
            out += out.empty() ? "" : "\n";
        } else if (code == '\n' && wasCr) {
            return; // CRLF: the CR was the line end
        } else if (code == '\t' || !hidden(code)) {
            if (space(code)) {
                out += out.empty() ? std::string_view{} : c;
            } else {
                out += c;
                end = out.size();
            }
        }
    });
    out.resize(end);
    return out;
}

std::size_t characterCount(std::string_view utf8) noexcept {
    std::size_t n = 0;
    for (const char c : utf8) {
        n += (static_cast<unsigned char>(c) & 0xC0U) != 0x80U ? 1 : 0;
    }
    return n;
}

bool looksLikeEmail(std::string_view text) noexcept {
    const auto at = text.find('@');
    if (at == 0 || at == std::string_view::npos || text.size() > kMaxFeedbackEmail) {
        return false;
    }
    const auto domain = text.substr(at + 1);
    const auto dot = domain.find('.');
    // A domain is labels with dots between them: none empty, so no dot first, last or doubled.
    if (dot == 0 || dot == std::string_view::npos || domain.back() == '.' ||
        domain.find("..") != std::string_view::npos) {
        return false;
    }
    for (const char c : text) {
        const auto u = static_cast<unsigned char>(c);
        if (u <= 0x20 || u == 0x7F ||
            std::string_view(",;:<>()[]\\\"").find(c) != std::string_view::npos) {
            return false;
        }
    }
    return domain.find('@') == std::string_view::npos;
}

std::optional<std::string> newSubmissionId(Entropy& entropy) {
    std::array<std::uint8_t, 16> bytes{};
    if (!entropy.fill(bytes.data(), bytes.size())) {
        return std::nullopt;
    }
    bytes[6] = static_cast<std::uint8_t>((bytes[6] & 0x0FU) | 0x40U); // version 4, random
    bytes[8] = static_cast<std::uint8_t>((bytes[8] & 0x3FU) | 0x80U); // RFC 9562's variant
    static constexpr char kHex[] = "0123456789abcdef";
    std::string id;
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) {
            id += '-';
        }
        id += kHex[bytes[i] >> 4];
        id += kHex[bytes[i] & 0x0FU];
    }
    return id;
}

FeedbackAnswer sendFeedback(Transport& transport, Entropy& entropy, const ApiConfig& config,
                            const Feedback& f) {
    FeedbackAnswer answer;
    // A key that isn't one could put anything in the header, and no server would take it.
    if (keyMode(config.publishableKey).empty() || !wire::idShaped(config.productId, "prd_")) {
        answer.kind = FeedbackAnswer::Kind::Unavailable;
        return answer;
    }
    HttpRequest request;
    request.method = "POST";
    request.path = "/v1/client/feedback";
    request.body = body(config, f);
    request.headers = {{"Authorization", "Bearer " + config.publishableKey},
                       {"Content-Type", "application/json"},
                       {"Accept", "application/json"},
                       {std::string(kSdkVersionHeader), std::string(kSdkVersion)}};
    if (auto id = newRequestId(entropy)) {
        request.headers.emplace(kRequestIdHeader, std::move(*id));
    }
    const HttpResponse response = transport.send(request);
    answer.status = response.status;
    if (response.status == 202) {
        answer.kind = FeedbackAnswer::Kind::Received;
    } else if (response.status >= 400 && response.status < 500) {
        answer.errorCode = wire::refused(response).errorCode;
        answer.kind = refusal(response.status, answer.errorCode);
    } // else no answer, a 5xx, or another 2xx or 3xx: a captive portal's page, not the API's
    return answer;
}

} // namespace afterglow
