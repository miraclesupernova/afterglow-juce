// Serial parsing and the check-symbol algorithm documented in serial.hpp.
#include "afterglow/serial.hpp"

#include <array>
#include <cstddef>

namespace afterglow {
namespace {

constexpr std::string_view kAlphabet = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
constexpr std::string_view kPrefix = "AGW-";
constexpr std::string_view kPrefixLetters = "AGW";
constexpr std::string_view kNbsp = "\xC2\xA0";
constexpr std::size_t kSymbols = 20;
constexpr std::size_t kPayloadSymbols = kSymbols - 1;
constexpr std::size_t kGroupSize = 5;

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

/// Length of the separator at the start of s ('-', ' ', tab, or UTF-8 NBSP), or 0.
std::size_t separatorLength(std::string_view s) noexcept {
    if (s.empty()) {
        return 0;
    }
    if (s[0] == '-' || s[0] == ' ' || s[0] == '\t') {
        return 1;
    }
    return s.substr(0, kNbsp.size()) == kNbsp ? kNbsp.size() : 0;
}

/// Strips ASCII whitespace and NBSP from both ends (spec v2, ASCII-only).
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
        if (s.substr(0, kNbsp.size()) == kNbsp) {
            s.remove_prefix(kNbsp.size());
            changed = true;
        }
        if (s.size() >= kNbsp.size() && s.substr(s.size() - kNbsp.size()) == kNbsp) {
            s.remove_suffix(kNbsp.size());
            changed = true;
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
            return failure(SerialError::BadLength);
        }
        symbols[count++] = kAlphabet[static_cast<std::size_t>(value)];
    }
    if (count != kSymbols) {
        return failure(SerialError::BadLength);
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
