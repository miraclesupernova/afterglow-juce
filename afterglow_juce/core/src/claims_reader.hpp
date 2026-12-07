/// @file claims_reader.hpp
/// The tokenizer under claims_json.cpp: reads the scalars a known claim may hold, crit's
/// array of strings, and skips any other JSON value. The payload is printable ASCII without
/// a backslash (checked first), so a string is everything between two quotes, and the only
/// whitespace is the space. Internal to afterglow-core.
#pragma once

#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace afterglow::detail::claimsjson {

/// The JSON type a known claim has.
enum class Kind { String, Integer, Bool };

/// A parsed scalar.
struct Value {
    Kind kind = Kind::String;
    std::string text;      ///< A string's contents.
    std::int64_t number{}; ///< An integer's value.
    bool flag = false;     ///< A boolean's value.
};

/// A cursor over one payload. Every method that fails leaves the payload refused, so none
/// rewinds.
class Reader {
  public:
    explicit Reader(std::string_view s) : s_(s) {}

    void skipSpaces() {
        while (pos_ < s_.size() && s_[pos_] == ' ') {
            ++pos_;
        }
    }
    bool take(char c) {
        skipSpaces();
        if (pos_ < s_.size() && s_[pos_] == c) {
            ++pos_;
            return true;
        }
        return false;
    }
    bool atEnd() const { return pos_ == s_.size(); }

    std::optional<std::string> string() {
        if (!take('"')) {
            return std::nullopt;
        }
        const auto close = s_.find('"', pos_);
        if (close == std::string_view::npos) {
            return std::nullopt;
        }
        std::string out(s_.substr(pos_, close - pos_));
        pos_ = close + 1;
        return out;
    }

    /// A scalar value. A JSON number that is not a plain integer in int64 range (a
    /// fraction, an exponent, a leading zero, overflow) is refused: every numeric claim is
    /// an integer, so the server would refuse it too. A fraction or exponent stops the
    /// digits, and the object then fails at the '.' or 'e' where a ',' or '}' must be.
    std::optional<Value> value() {
        skipSpaces();
        if (pos_ >= s_.size()) {
            return std::nullopt;
        }
        const char c = s_[pos_];
        if (c == '"') {
            auto text = string();
            return text ? std::optional<Value>(Value{Kind::String, *text, 0, false}) : std::nullopt;
        }
        if (literal("true")) {
            return Value{Kind::Bool, {}, 0, true};
        }
        if (literal("false")) {
            return Value{Kind::Bool, {}, 0, false};
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            return integer();
        }
        return std::nullopt; // null, arrays, objects
    }

    /// An array of strings, as crit is; nothing for any other value.
    std::optional<std::vector<std::string>> strings() {
        std::vector<std::string> out;
        if (!take('[')) {
            return std::nullopt;
        }
        while (!take(']')) {
            if (!out.empty() && !take(',')) {
                return std::nullopt;
            }
            auto item = string();
            if (!item) {
                return std::nullopt;
            }
            out.push_back(std::move(*item));
        }
        return out;
    }

    /// Skips any JSON value (RFC 8259) nesting arrays and objects at most depth deep: an
    /// unknown claim's, which is read for its extent only. Repeated keys inside it are
    /// not looked for; the server's decoder does not look either.
    bool skip(int depth) {
        skipSpaces();
        if (pos_ >= s_.size()) {
            return false;
        }
        const char c = s_[pos_];
        if (c == '[' || c == '{') {
            return depth > 0 && skipContainer(depth - 1);
        }
        if (c == '"') {
            return string().has_value();
        }
        if (literal("true") || literal("false") || literal("null")) {
            return true;
        }
        return number();
    }

  private:
    bool skipContainer(int depth) {
        const char close = s_[pos_] == '[' ? ']' : '}';
        ++pos_;
        bool first = true;
        while (!take(close)) {
            if (!first && !take(',')) {
                return false;
            }
            first = false;
            if (close == '}' && (!string() || !take(':'))) {
                return false;
            }
            if (!skip(depth)) {
                return false;
            }
        }
        return true;
    }

    /// A JSON number of any form: -?(0|[1-9][0-9]*)(.[0-9]+)?([eE][+-]?[0-9]+)?
    bool number() {
        auto digits = [this] {
            const auto start = pos_;
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') {
                ++pos_;
            }
            return pos_ - start;
        };
        auto at = [this](char c) { return pos_ < s_.size() && s_[pos_] == c; };
        if (at('-')) {
            ++pos_;
        }
        const bool zero = at('0');
        const auto whole = digits();
        if (whole == 0 || (zero && whole > 1)) {
            return false;
        }
        if (at('.')) {
            ++pos_;
            if (digits() == 0) {
                return false;
            }
        }
        if (at('e') || at('E')) {
            ++pos_;
            if (at('+') || at('-')) {
                ++pos_;
            }
            if (digits() == 0) {
                return false;
            }
        }
        return true;
    }

    bool literal(std::string_view word) {
        if (s_.substr(pos_, word.size()) != word) {
            return false;
        }
        pos_ += word.size();
        return true;
    }

    std::optional<Value> integer() {
        const bool negative = s_[pos_] == '-';
        pos_ += negative ? 1 : 0;
        const auto start = pos_;
        while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') {
            ++pos_;
        }
        const auto digits = s_.substr(start, pos_ - start);
        if (digits.empty() || (digits.size() > 1 && digits[0] == '0')) {
            return std::nullopt;
        }
        // Accumulate negatively: int64's range is one larger below zero.
        std::int64_t v = 0;
        constexpr auto lowest = std::numeric_limits<std::int64_t>::min();
        for (const char d : digits) {
            const int digit = d - '0';
            if (v < (lowest + digit) / 10) {
                return std::nullopt;
            }
            v = v * 10 - digit;
        }
        if (!negative) {
            if (v == lowest) {
                return std::nullopt;
            }
            v = -v;
        }
        return Value{Kind::Integer, {}, v, false};
    }

    std::string_view s_;
    std::size_t pos_ = 0;
};

} // namespace afterglow::detail::claimsjson
