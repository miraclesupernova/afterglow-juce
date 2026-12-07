/// @file download.cpp
/// An installer's name and its bytes, checked before the plugin keeps either.
#include "afterglow/download.hpp"

#include "utf8.hpp"

#include <algorithm>
#include <array>
#include <string>

namespace afterglow {
namespace {

constexpr std::size_t kMaxNameBytes = 120;

/// Characters that point the text the other way. One could make "gpj.exe" read as an
/// image's name.
bool directionMark(char32_t c) {
    return c == 0x200E || c == 0x200F || (c >= 0x202A && c <= 0x202E) ||
           (c >= 0x2066 && c <= 0x2069);
}

/// The UTF-8 sequence at s[i], decoded, and its length; a lone byte for anything malformed.
std::pair<char32_t, std::size_t> decodeAt(std::string_view s, std::size_t i) {
    const auto b = static_cast<unsigned char>(s[i]);
    const std::size_t n = b < 0x80 ? 1 : b >= 0xF0 ? 4 : b >= 0xE0 ? 3 : b >= 0xC0 ? 2 : 1;
    if (n == 1 || i + n > s.size()) {
        return {b, 1};
    }
    char32_t c = b & (0xFF >> (n + 1));
    for (std::size_t k = 1; k < n; ++k) {
        c = (c << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3F);
    }
    return {c, n};
}

bool refusedByAFileSystem(char32_t c) {
    return c < 0x20 || c == 0x7F || c == '<' || c == '>' || c == ':' || c == '"' || c == '/' ||
           c == '\\' || c == '|' || c == '?' || c == '*';
}

/// Whether stem, before its first dot, is a device name Windows reserves (CON, COM1...).
bool reservedOnWindows(std::string_view name) {
    std::string stem(name.substr(0, name.find('.')));
    while (!stem.empty() && stem.back() == ' ') {
        stem.pop_back();
    }
    std::transform(stem.begin(), stem.end(), stem.begin(),
                   [](char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 32) : c; });
    static constexpr std::array<const char*, 4> kPlain = {"CON", "PRN", "AUX", "NUL"};
    if (std::find_if(kPlain.begin(), kPlain.end(), [&](const char* r) { return stem == r; }) !=
        kPlain.end()) {
        return true;
    }
    return stem.size() == 4 && (stem.compare(0, 3, "COM") == 0 || stem.compare(0, 3, "LPT") == 0) &&
           stem[3] >= '0' && stem[3] <= '9';
}

bool hexShaped(std::string_view h) {
    return h.size() == 64 && std::all_of(h.begin(), h.end(), [](char c) {
               return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
           });
}

bool artifactIdShaped(std::string_view id) {
    return id.size() > 4 && id.size() <= 64 && id.substr(0, 4) == "art_" &&
           std::all_of(id.begin() + 4, id.end(),
                       [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z'); });
}

/// Where name's extension starts: its last dot, when what follows is a short run of letters
/// and digits with a letter in it ("Meridian 1.4.0" has none); else name's end.
std::size_t extensionAt(std::string_view name) {
    const std::size_t dot = name.rfind('.');
    if (dot == std::string_view::npos || dot == 0 || name.size() - dot > 9) {
        return name.size();
    }
    const std::string_view ext = name.substr(dot + 1);
    const bool alnum = std::all_of(ext.begin(), ext.end(), [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
    });
    const bool letter = std::any_of(ext.begin(), ext.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
    });
    return alnum && letter && !ext.empty() ? dot : name.size();
}

} // namespace

bool installerShaped(const Installer& i) {
    return artifactIdShaped(i.id) && i.size > 0 && i.size <= kMaxInstallerBytes &&
           hexShaped(i.sha256) && !installerFileName(i.fileName).empty();
}

std::string_view buildArch() noexcept {
#if defined(__aarch64__) || defined(_M_ARM64)
    return "arm64";
#elif defined(__x86_64__) || defined(_M_X64)
    return "x64";
#else
    return {};
#endif
}

std::string installerFileName(std::string_view name) {
    const std::size_t slash = name.find_last_of("/\\");
    if (slash != std::string_view::npos) {
        name.remove_prefix(slash + 1);
    }
    std::string out;
    for (std::size_t i = 0; i < name.size();) {
        const auto [c, n] = decodeAt(name, i);
        if (!refusedByAFileSystem(c) && !directionMark(c)) {
            out.append(name.substr(i, n));
        }
        i += n;
    }
    if (!utf8::valid(out)) {
        return {};
    }
    // A leading dot hides the file; Windows drops trailing dots and spaces.
    const std::size_t first = out.find_first_not_of(". ");
    const std::size_t last = out.find_last_not_of(". ");
    if (first == std::string::npos) {
        return {};
    }
    out = out.substr(first, last - first + 1);
    if (out.size() > kMaxNameBytes) {
        const std::size_t ext = extensionAt(out);
        const std::string tail = out.substr(ext);
        out = std::string(utf8::cut(out.substr(0, ext), kMaxNameBytes - tail.size())) + tail;
    }
    if (reservedOnWindows(out)) {
        out = "_" + out;
    }
    return out;
}

std::string numberedFileName(std::string_view name, int n) {
    if (n < 2) {
        return std::string(name);
    }
    const std::size_t ext = extensionAt(name);
    return std::string(name.substr(0, ext)) + " (" + std::to_string(n) + ")" +
           std::string(name.substr(ext));
}

InstallerCheck::InstallerCheck(Installer installer) : installer_(std::move(installer)) {}

bool InstallerCheck::add(const std::uint8_t* data, std::size_t size) {
    if (over_ || size > installer_.size - received_) {
        over_ = true;
        return false;
    }
    hash_.update(data, size);
    received_ += size;
    return true;
}

double InstallerCheck::fraction() const noexcept {
    return installer_.size == 0
               ? 0.0
               : static_cast<double>(received_) / static_cast<double>(installer_.size);
}

bool InstallerCheck::matches() {
    return !over_ && received_ == installer_.size && hash_.finishHex() == installer_.sha256;
}

} // namespace afterglow
