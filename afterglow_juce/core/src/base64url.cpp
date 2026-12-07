/// @file base64url.cpp
/// Strict unpadded base64url decoding, and encoding.
#include "base64url.hpp"

#include <cstdint>

namespace afterglow::detail {
namespace {

int symbol(char c) {
    if (c >= 'A' && c <= 'Z') {
        return c - 'A';
    }
    if (c >= 'a' && c <= 'z') {
        return c - 'a' + 26;
    }
    if (c >= '0' && c <= '9') {
        return c - '0' + 52;
    }
    if (c == '-') {
        return 62;
    }
    if (c == '_') {
        return 63;
    }
    return -1;
}

} // namespace

std::optional<std::string> base64urlDecode(std::string_view s) {
    if (s.size() % 4 == 1) {
        return std::nullopt;
    }
    std::string out;
    out.reserve(s.size() * 3 / 4);
    std::uint32_t bits = 0;
    int held = 0;
    for (const char c : s) {
        const int v = symbol(c);
        if (v < 0) {
            return std::nullopt;
        }
        bits = (bits << 6) | static_cast<std::uint32_t>(v);
        held += 6;
        if (held >= 8) {
            held -= 8;
            out.push_back(static_cast<char>((bits >> held) & 0xFFu));
        }
    }
    // The bits left over pad the last byte: a canonical encoding leaves them zero.
    if ((bits & ((1u << held) - 1u)) != 0) {
        return std::nullopt;
    }
    return out;
}

std::string base64urlEncode(std::string_view bytes) {
    static constexpr char kAlphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string out;
    out.reserve((bytes.size() * 4 + 2) / 3);
    std::uint32_t bits = 0;
    int held = 0;
    for (const char c : bytes) {
        bits = (bits << 8) | static_cast<unsigned char>(c);
        held += 8;
        while (held >= 6) {
            held -= 6;
            out.push_back(kAlphabet[(bits >> held) & 0x3Fu]);
        }
    }
    if (held > 0) {
        out.push_back(kAlphabet[(bits << (6 - held)) & 0x3Fu]);
    }
    return out;
}

std::string base64Encode(std::string_view bytes) {
    // The alphabets differ only in their last two characters.
    std::string out = base64urlEncode(bytes);
    for (char& c : out) {
        c = c == '-' ? '+' : c == '_' ? '/' : c;
    }
    out.append((4 - out.size() % 4) % 4, '=');
    return out;
}

} // namespace afterglow::detail
