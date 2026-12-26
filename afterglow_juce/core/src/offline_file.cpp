/// @file offline_file.cpp
/// Offline file armor, headers and values, as offline_file.go reads them.
#include "afterglow/offline_file.hpp"

#include "afterglow/token.hpp"
#include "utf8.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <vector>

namespace afterglow {
namespace {

constexpr std::string_view kRequestLabel = "AFTERGLOW DEVICE REQUEST";
constexpr std::string_view kLicenseLabel = "AFTERGLOW LICENSE";

bool isDigit(char c) {
    return c >= '0' && c <= '9';
}
bool isLower(char c) {
    return c >= 'a' && c <= 'z';
}
bool isB64(char c) {
    return isDigit(c) || isLower(c) || (c >= 'A' && c <= 'Z') || c == '-' || c == '_';
}

/// s is prefix followed by min..max characters that each pass ok.
template <typename Pred>
bool matches(std::string_view s, std::string_view prefix, std::size_t min, std::size_t max,
             Pred ok) {
    if (s.substr(0, prefix.size()) != prefix) {
        return false;
    }
    const auto rest = s.substr(prefix.size());
    return rest.size() >= min && rest.size() <= max && std::all_of(rest.begin(), rest.end(), ok);
}

std::string_view trimLine(std::string_view s) {
    auto edge = [](char c) { return c == ' ' || c == '\t' || c == '\r'; };
    while (!s.empty() && edge(s.front())) {
        s.remove_prefix(1);
    }
    while (!s.empty() && edge(s.back())) {
        s.remove_suffix(1);
    }
    return s;
}

/// Rules 1 and 2: the trimmed lines between label's BEGIN and END lines.
std::optional<std::vector<std::string>> armored(std::string_view text, std::string_view label) {
    if (text.size() > kMaxOfflineFileBytes) {
        return std::nullopt;
    }
    const std::string begin = "-----BEGIN " + std::string(label) + "-----";
    const std::string end = "-----END " + std::string(label) + "-----";
    std::vector<std::string> body;
    bool inside = false;
    for (std::size_t from = 0; from <= text.size();) {
        const auto nl = std::min(text.find('\n', from), text.size());
        const auto line = trimLine(text.substr(from, nl - from));
        from = nl + 1;
        if (!inside) {
            inside = line == begin;
        } else if (line == end) {
            return body;
        } else if (line.substr(0, 5) == "-----" ||
                   !std::all_of(line.begin(), line.end(),
                                [](char c) { return c >= 0x20 && c <= 0x7E; })) {
            return std::nullopt;
        } else {
            body.emplace_back(line);
        }
    }
    return std::nullopt;
}

/// Rule 3: "Key: value" lines, each of required exactly once, each of optional at most once,
/// any other at most once, and left out; Version is 1.
std::optional<std::map<std::string, std::string>>
headers(const std::vector<std::string>& lines, std::size_t count,
        std::initializer_list<std::string_view> required,
        std::initializer_list<std::string_view> optional = {}) {
    std::map<std::string, std::string> h;
    std::set<std::string> seen;
    std::size_t present = 0;
    for (std::size_t i = 0; i < count; ++i) {
        const std::string_view line = lines[i];
        const auto colon = line.find(':');
        if (colon == std::string_view::npos) {
            return std::nullopt;
        }
        const std::string key(line.substr(0, colon));
        auto value = line.substr(colon + 1);
        while (!value.empty() && (value.front() == ' ' || value.front() == '\t')) {
            value.remove_prefix(1);
        }
        const bool need = std::find(required.begin(), required.end(), key) != required.end();
        const bool may = std::find(optional.begin(), optional.end(), key) != optional.end();
        if (key.empty() || value.empty() || !seen.insert(key).second) {
            return std::nullopt;
        }
        present += need ? 1 : 0;
        if (need || may) { // else a later version's
            h[key] = std::string(value);
        }
    }
    if (present != required.size() || h["Version"] != "1") {
        return std::nullopt;
    }
    return h;
}

int dateField(std::string_view s) {
    int n = 0;
    for (const char c : s) {
        n = n * 10 + (c - '0');
    }
    return n;
}

/// Rule 3's Expires: the pattern, then a real date and time.
bool validExpires(std::string_view v) {
    static constexpr std::string_view kShape = "dddd-dd-ddTdd:dd:ddZ";
    if (v.size() != kShape.size()) {
        return false;
    }
    for (std::size_t i = 0; i < v.size(); ++i) {
        if (kShape[i] == 'd' ? !isDigit(v[i]) : v[i] != kShape[i]) {
            return false;
        }
    }
    const int year = dateField(v.substr(0, 4)), month = dateField(v.substr(5, 2));
    const int day = dateField(v.substr(8, 2));
    const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    static constexpr int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12 || day < 1) {
        return false;
    }
    const int last = kDays[month - 1] + (month == 2 && leap ? 1 : 0);
    return day <= last && dateField(v.substr(11, 2)) < 24 && dateField(v.substr(14, 2)) < 60 &&
           dateField(v.substr(17, 2)) < 60;
}

/// A token of three non-empty base64url parts, within the size limit.
bool tokenShaped(std::string_view t) {
    if (t.size() > kMaxTokenBytes) {
        return false;
    }
    int dots = 0;
    char previous = '.';
    for (const char c : t) {
        if (c == '.') {
            if (previous == '.') {
                return false;
            }
            ++dots;
        } else if (!isB64(c)) {
            return false;
        }
        previous = c;
    }
    return dots == 2 && previous != '.';
}

/// Rule 4's computer details: the optional request headers, in the order written, and the
/// field each fills.
constexpr std::size_t kMaxDetailBytes = 200;
constexpr std::string_view kUpperHex = "0123456789ABCDEF";

struct DetailKey {
    std::string_view key;
    std::string DeviceDetails::* field;
};
constexpr DetailKey kDetailKeys[] = {{"Computer", &DeviceDetails::name},
                                     {"OS", &DeviceDetails::os},
                                     {"Host", &DeviceDetails::host},
                                     {"Format", &DeviceDetails::format},
                                     {"Plugin-Version", &DeviceDetails::pluginVersion}};

constexpr std::string_view kSdkKey = "SDK";

bool isControl(unsigned char c) {
    return c < 0x20 || c == 0x7F;
}

/// v as written: controls dropped, spaces trimmed, cut to the limit, then encoded.
std::string encodeDetail(std::string_view v) {
    std::string plain;
    for (const char c : v) {
        if (!isControl(static_cast<unsigned char>(c))) {
            plain += c;
        }
    }
    std::string_view s = trimLine(plain);
    s = utf8::cut(s, kMaxDetailBytes);
    while (!s.empty() && s.back() == ' ') {
        s.remove_suffix(1);
    }
    std::string out;
    for (const char ch : s) {
        const auto c = static_cast<unsigned char>(ch);
        if (c == '%' || c > 0x7E) {
            out += '%';
            out += kUpperHex[c >> 4];
            out += kUpperHex[c & 0xF];
        } else {
            out += ch;
        }
    }
    return out;
}

/// A detail header's value decoded, or nothing if it breaks rule 4.
std::optional<std::string> decodeDetail(std::string_view v) {
    std::string out;
    for (std::size_t i = 0; i < v.size(); ++i) {
        if (v[i] != '%') {
            out += v[i];
            continue;
        }
        if (i + 2 >= v.size()) {
            return std::nullopt;
        }
        const auto hi = kUpperHex.find(v[i + 1]), lo = kUpperHex.find(v[i + 2]);
        if (hi == std::string_view::npos || lo == std::string_view::npos) {
            return std::nullopt;
        }
        out += static_cast<char>(hi << 4 | lo);
        i += 2;
    }
    const bool controls = std::any_of(
        out.begin(), out.end(), [](char c) { return isControl(static_cast<unsigned char>(c)); });
    if (out.size() > kMaxDetailBytes || controls || !utf8::valid(out)) {
        return std::nullopt;
    }
    return out;
}

std::string armor(std::string_view label, const std::vector<std::string>& lines) {
    std::string s = "-----BEGIN " + std::string(label) + "-----\n";
    for (const auto& l : lines) {
        s += l + "\n";
    }
    return s + "-----END " + std::string(label) + "-----\n";
}

} // namespace

std::string deviceRequestText(const DeviceRequest& r) {
    std::vector<std::string> lines{"Version: 1", "Product: " + r.productId, "Device: " + r.deviceId,
                                   "Nonce: " + r.nonce};
    for (const auto& d : kDetailKeys) {
        const auto value = encodeDetail(r.device.*d.field);
        if (!value.empty()) {
            lines.push_back(std::string(d.key) + ": " + value);
        }
    }
    if (const auto sdk = encodeDetail(r.sdkVersion); !sdk.empty()) {
        lines.push_back(std::string(kSdkKey) + ": " + sdk);
    }
    return armor(kRequestLabel, lines);
}

std::optional<DeviceRequest> parseDeviceRequest(std::string_view text) noexcept {
    try {
        const auto lines = armored(text, kRequestLabel);
        auto h = lines ? headers(*lines, lines->size(), {"Version", "Product", "Device", "Nonce"},
                                 {"Computer", "OS", "Host", "Format", "Plugin-Version", kSdkKey})
                       : std::nullopt;
        if (!h) {
            return std::nullopt;
        }
        DeviceRequest r{(*h)["Product"], (*h)["Device"], (*h)["Nonce"], {}};
        for (const auto& d : kDetailKeys) {
            const auto found = h->find(std::string(d.key));
            if (found == h->end()) {
                continue;
            }
            auto value = decodeDetail(found->second);
            if (!value) {
                return std::nullopt;
            }
            r.device.*d.field = std::move(*value);
        }
        if (const auto sdk = h->find(std::string(kSdkKey)); sdk != h->end()) {
            auto value = decodeDetail(sdk->second);
            if (!value) {
                return std::nullopt;
            }
            r.sdkVersion = std::move(*value);
        }
        const bool device = matches(r.deviceId, "agd1_", 1, 75, isB64) ||
                            matches(r.deviceId, "agp1_", 1, 75, isB64) ||
                            matches(r.deviceId, "agn1_", 1, 75, isB64);
        auto lowerOrDigit = [](char c) { return isDigit(c) || isLower(c); };
        if (!matches(r.productId, "prd_", 1, 60, lowerOrDigit) || !device ||
            !matches(r.nonce, "", 16, 64, isB64)) {
            return std::nullopt;
        }
        return r;
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<LicenseFile> parseLicenseFile(std::string_view text) noexcept {
    try {
        const auto lines = armored(text, kLicenseLabel);
        if (!lines) {
            return std::nullopt;
        }
        const auto blank = std::find(lines->begin(), lines->end(), std::string());
        if (blank == lines->end() ||
            std::find(blank + 1, lines->end(), std::string()) != lines->end()) {
            return std::nullopt;
        }
        auto h = headers(*lines, static_cast<std::size_t>(blank - lines->begin()),
                         {"Version", "License", "Product", "Device", "Expires", "Credential"});
        if (!h) {
            return std::nullopt;
        }
        LicenseFile f{(*h)["Credential"], {}};
        for (auto it = blank + 1; it != lines->end(); ++it) {
            f.token += *it;
        }
        auto base32 = [](char c) { return isLower(c) || (c >= '2' && c <= '7'); };
        if (!validExpires((*h)["Expires"]) || !matches(f.credential, "agdc_", 32, 32, base32) ||
            !tokenShaped(f.token)) {
            return std::nullopt;
        }
        return f;
    } catch (...) {
        return std::nullopt;
    }
}

} // namespace afterglow
