/// @file utf8.hpp
/// UTF-8 helpers for the text the plugin sends about the computer: cut without
/// splitting a character, and check a decoded value.
#pragma once

#include <cstddef>
#include <string_view>

namespace afterglow::utf8 {

/// s cut to at most max bytes, before any character that would not fit whole.
inline std::string_view cut(std::string_view s, std::size_t max) {
    if (s.size() <= max) {
        return s;
    }
    std::size_t end = max;
    while (end > 0 && (static_cast<unsigned char>(s[end]) & 0xC0) == 0x80) {
        --end; // s[end] continues a sequence: cut before the sequence starts
    }
    return s.substr(0, end);
}

/// Whether s is well-formed UTF-8: shortest forms, no surrogates, nothing past U+10FFFF
/// (RFC 3629).
inline bool valid(std::string_view s) {
    std::size_t i = 0;
    while (i < s.size()) {
        const auto c = static_cast<unsigned char>(s[i]);
        std::size_t n = 0;
        unsigned char lo = 0x80, hi = 0xBF;
        if (c < 0x80) {
            ++i;
            continue;
        }
        if (c >= 0xC2 && c <= 0xDF) {
            n = 1;
        } else if (c >= 0xE0 && c <= 0xEF) {
            n = 2;
            lo = c == 0xE0 ? 0xA0 : 0x80;
            hi = c == 0xED ? 0x9F : 0xBF;
        } else if (c >= 0xF0 && c <= 0xF4) {
            n = 3;
            lo = c == 0xF0 ? 0x90 : 0x80;
            hi = c == 0xF4 ? 0x8F : 0xBF;
        } else {
            return false;
        }
        if (i + n >= s.size()) {
            return false; // the sequence runs past the end
        }
        for (std::size_t k = 1; k <= n; ++k) {
            const auto b = static_cast<unsigned char>(s[i + k]);
            if (k == 1 ? (b < lo || b > hi) : (b & 0xC0) != 0x80) {
                return false;
            }
        }
        i += n + 1;
    }
    return true;
}

} // namespace afterglow::utf8
