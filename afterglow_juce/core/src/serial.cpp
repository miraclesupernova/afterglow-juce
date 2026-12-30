// Serial parsing and the check-symbol algorithm documented in serial.hpp.
#include "afterglow/serial.hpp"

#include <array>
#include <cstddef>

namespace afterglow {
namespace {

constexpr std::string_view kAlphabet = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
constexpr std::string_view kPrefix = "AGW-";
constexpr std::string_view kPrefixLetters = "AGW";
constexpr std::size_t kSymbols = 20;
constexpr std::size_t kPayloadSymbols = kSymbols - 1;
constexpr std::size_t kGroupSize = 5;

/// What a copied serial picks up unseen, in UTF-8 (serial.hpp lists them).
constexpr std::string_view kBlanks[] = {
    "\xC2\xA0",     "\xE2\x80\x87", "\xE2\x80\xAF",                 // U+00A0, U+2007, U+202F
    "\xE2\x80\x8B", "\xE2\x80\x8C", "\xE2\x80\x8D", "\xE2\x81\xA0", // U+200B to U+200D, U+2060
    "\xE2\x80\x8E", "\xE2\x80\x8F", "\xC2\xAD",                     // U+200E, U+200F, U+00AD
    "\xEF\xBB\xBF",                                                 // U+FEFF
};
/// What word processors make of "-": U+2010 to U+2015, U+2212.
constexpr std::string_view kDashes[] = {
    "\xE2\x80\x90", "\xE2\x80\x91", "\xE2\x80\x92", "\xE2\x80\x93",
    "\xE2\x80\x94", "\xE2\x80\x95", "\xE2\x88\x92",
};

/// Maps a symbol to its Crockford value after aliasing, or -1 when invalid.
int decodeSymbol(char c) noexcept {
    if (c >= 'a' && c <= 'z') {
        c = static_cast<char>(c - 'a' + 'A');
    }
    if (c == 'I' || c == 'L') {
        c = '1';
    } else if (c == 'O') {
        c = '0';
    }
    const auto pos = kAlphabet.find(c);
    return pos == std::string_view::npos ? -1 : static_cast<int>(pos);
}

/// Length of the one of chars that s starts with, or 0.
template <std::size_t N>
std::size_t prefixLength(std::string_view s, const std::string_view (&chars)[N]) noexcept {
    for (const auto c : chars) {
        if (s.substr(0, c.size()) == c) {
            return c.size();
        }
    }
    return 0;
}

/// Length of the separator at the start of s ('-', ' ', tab, a blank or a dash), or 0.
std::size_t separatorLength(std::string_view s) noexcept {
    if (s.empty()) {
        return 0;
    }
    if (s[0] == '-' || s[0] == ' ' || s[0] == '\t') {
        return 1;
    }
    const auto blank = prefixLength(s, kBlanks);
    return blank > 0 ? blank : prefixLength(s, kDashes);
}

/// Strips ASCII whitespace and blanks from both ends.
std::string_view trim(std::string_view s) noexcept {
    const auto isSpace = [](char c) {
        return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f';
    };
    for (bool changed = true; changed;) {
        changed = false;
        while (!s.empty() && isSpace(s.front())) {
            s.remove_prefix(1);
            changed = true;
        }
        while (!s.empty() && isSpace(s.back())) {
            s.remove_suffix(1);
            changed = true;
        }
        if (const auto blank = prefixLength(s, kBlanks); blank > 0) {
            s.remove_prefix(blank);
            changed = true;
        }
        for (const auto blank : kBlanks) {
            if (s.size() >= blank.size() && s.substr(s.size() - blank.size()) == blank) {
                s.remove_suffix(blank.size());
                changed = true;
            }
        }
    }
    return s;
}

/// True when s starts with "AGW" (ASCII case-insensitive), with or without a separator.
bool hasAfterglowPrefix(std::string_view s) noexcept {
    if (s.size() < kPrefixLetters.size()) {
        return false;
    }
    for (std::size_t i = 0; i < kPrefixLetters.size(); ++i) {
        const char c = s[i];
        const char upper = (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
        if (upper != kPrefixLetters[i]) {
            return false;
        }
    }
    return true;
}

/// Multiplies by x in GF(32) with modulus x^5 + x^2 + 1.
unsigned gfDouble(unsigned s) noexcept {
    s <<= 1U;
    if ((s & 0x20U) != 0U) {
        s ^= 0x25U;
    }
    return s;
}

ParsedSerial failure(SerialError error) {
    ParsedSerial out;
    out.format = SerialFormat::Afterglow;
    out.error = error;
    return out;
}

std::string formatCanonical(std::string_view symbols) {
    std::string out(kPrefix);
    for (std::size_t i = 0; i < symbols.size(); ++i) {
        if (i > 0 && i % kGroupSize == 0) {
            out.push_back('-');
        }
        out.push_back(symbols[i]);
    }
    return out;
}

} // namespace

char serialCheckSymbol(std::string_view payload) {
    if (payload.size() != kPayloadSymbols) {
        return '\0';
    }
    unsigned state = 0;
    for (const char c : payload) {
        const int value = decodeSymbol(c);
        if (value < 0) {
            return '\0';
        }
        state = gfDouble(state) ^ static_cast<unsigned>(value);
    }
    return kAlphabet[gfDouble(state)];
}

ParsedSerial parseSerial(std::string_view input) {
    const std::string_view trimmed = trim(input);
    if (trimmed.empty()) {
        ParsedSerial out;
        out.error = SerialError::Empty;
        return out;
    }
    if (!hasAfterglowPrefix(trimmed)) {
        ParsedSerial out;
        out.format = SerialFormat::Legacy;
        out.canonical = std::string(trimmed);
        return out;
    }

    std::array<char, kSymbols> symbols{};
    std::size_t count = 0;
    std::string_view rest = trimmed.substr(kPrefixLetters.size());
    while (!rest.empty()) {
        if (const auto sep = separatorLength(rest); sep > 0) {
            rest.remove_prefix(sep);
            continue;
        }
        const int value = decodeSymbol(rest.front());
        rest.remove_prefix(1);
        if (value < 0) {
            return failure(SerialError::BadCharacter);
        }
        if (count == kSymbols) {
            return failure(SerialError::WrongLength);
        }
        symbols[count++] = kAlphabet[static_cast<std::size_t>(value)];
    }
    if (count != kSymbols) {
        return failure(SerialError::WrongLength);
    }

    const std::string_view all(symbols.data(), kSymbols);
    if (serialCheckSymbol(all.substr(0, kPayloadSymbols)) != all.back()) {
        return failure(SerialError::CheckMismatch);
    }
    ParsedSerial out;
    out.format = SerialFormat::Afterglow;
    out.canonical = formatCanonical(all);
    return out;
}

} // namespace afterglow
