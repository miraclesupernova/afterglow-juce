/// @file json.cpp
/// A recursive-descent JSON reader with a depth limit, and a string quoter.
#include "json.hpp"

#include <cstdint>

namespace afterglow::detail {
namespace {

class JsonReader {
  public:
    explicit JsonReader(std::string_view s) : s_(s) {}

    std::optional<JsonValue> document() {
        JsonValue v;
        if (!value(v, 0)) {
            return std::nullopt;
        }
        space();
        return at_ == s_.size() ? std::optional<JsonValue>(std::move(v)) : std::nullopt;
    }

  private:
    std::string_view s_;
    std::size_t at_ = 0;

    void space() {
        while (at_ < s_.size() &&
               (s_[at_] == ' ' || s_[at_] == '\t' || s_[at_] == '\n' || s_[at_] == '\r')) {
            ++at_;
        }
    }
    bool take(char c) {
        if (at_ < s_.size() && s_[at_] == c) {
            ++at_;
            return true;
        }
        return false;
    }
    bool word(std::string_view w) {
        if (s_.substr(at_, w.size()) != w) {
            return false;
        }
        at_ += w.size();
        return true;
    }

    bool value(JsonValue& v, int depth) {
        space();
        if (at_ >= s_.size() || depth > kMaxJsonDepth) {
            return false;
        }
        switch (s_[at_]) {
        case '{':
            v.type = JsonValue::Type::Object;
            return object(v, depth);
        case '[':
            v.type = JsonValue::Type::Array;
            return array(v, depth);
        case '"':
            v.type = JsonValue::Type::String;
            return string(v.text);
        case 't':
            v.type = JsonValue::Type::Bool;
            v.boolean = true;
            return word("true");
        case 'f':
            v.type = JsonValue::Type::Bool;
            return word("false");
        case 'n':
            return word("null");
        default:
            v.type = JsonValue::Type::Number;
            return number(v.text);
        }
    }

    bool object(JsonValue& v, int depth) {
        ++at_;
        space();
        if (take('}')) {
            return true;
        }
        do {
            space();
            std::string key;
            if (!string(key)) {
                return false;
            }
            if (v.member(key) != nullptr) {
                return false; // readers that keep the first and the last would disagree
            }
            space();
            JsonValue member;
            if (!take(':') || !value(member, depth + 1)) {
                return false;
            }
            v.members.emplace_back(std::move(key), std::move(member));
            space();
        } while (take(','));
        return take('}');
    }

    bool array(JsonValue& v, int depth) {
        ++at_;
        space();
        if (take(']')) {
            return true;
        }
        do {
            JsonValue item;
            if (!value(item, depth + 1)) {
                return false;
            }
            v.items.push_back(std::move(item));
            space();
        } while (take(','));
        return take(']');
    }

    bool digits() {
        const auto from = at_;
        while (at_ < s_.size() && s_[at_] >= '0' && s_[at_] <= '9') {
            ++at_;
        }
        return at_ > from;
    }

    bool number(std::string& out) {
        const auto from = at_;
        take('-');
        if (take('0')) {
            // a leading zero stands alone
        } else if (!digits()) {
            return false;
        }
        if (take('.') && !digits()) {
            return false;
        }
        if (take('e') || take('E')) {
            if (!take('+')) {
                take('-');
            }
            if (!digits()) {
                return false;
            }
        }
        out.assign(s_.substr(from, at_ - from));
        return true;
    }

    bool hex4(std::uint32_t& out) {
        if (s_.size() - at_ < 4) {
            return false;
        }
        out = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = s_[at_++];
            const int d = c >= '0' && c <= '9'   ? c - '0'
                          : c >= 'a' && c <= 'f' ? c - 'a' + 10
                          : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                                 : -1;
            if (d < 0) {
                return false;
            }
            out = out * 16 + static_cast<std::uint32_t>(d);
        }
        return true;
    }

    static void utf8(std::string& out, std::uint32_t cp) {
        if (cp < 0x80) {
            out.push_back(static_cast<char>(cp));
        } else if (cp < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    bool escape(std::string& out) {
        if (at_ >= s_.size()) {
            return false;
        }
        const char c = s_[at_++];
        static constexpr std::string_view kFrom = "\"\\/bfnrt", kTo = "\"\\/\b\f\n\r\t";
        if (const auto i = kFrom.find(c); i != std::string_view::npos) {
            out.push_back(kTo[i]);
            return true;
        }
        std::uint32_t cp = 0;
        if (c != 'u' || !hex4(cp) || (cp >= 0xDC00 && cp <= 0xDFFF)) {
            return false;
        }
        if (cp >= 0xD800 && cp <= 0xDBFF) {
            std::uint32_t low = 0;
            if (!take('\\') || !take('u') || !hex4(low) || low < 0xDC00 || low > 0xDFFF) {
                return false;
            }
            cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
        }
        utf8(out, cp);
        return true;
    }

    bool string(std::string& out) {
        if (!take('"')) {
            return false;
        }
        while (at_ < s_.size()) {
            const char c = s_[at_++];
            if (c == '"') {
                return true;
            }
            if (static_cast<unsigned char>(c) < 0x20) {
                return false;
            }
            if (c != '\\') {
                out.push_back(c);
            } else if (!escape(out)) {
                return false;
            }
        }
        return false;
    }
};

} // namespace

const JsonValue* JsonValue::member(std::string_view key) const noexcept {
    for (const auto& [k, v] : members) {
        if (k == key) {
            return &v;
        }
    }
    return nullptr;
}

std::optional<std::string> JsonValue::stringMember(std::string_view key) const {
    const auto* v = member(key);
    if (v == nullptr || v->type != Type::String) {
        return std::nullopt;
    }
    return v->text;
}

std::optional<JsonValue> parseJson(std::string_view text) {
    return JsonReader(text).document();
}

std::string jsonQuote(std::string_view s) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out = "\"";
    for (const char c : s) {
        const auto u = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\') {
            out.push_back('\\');
            out.push_back(c);
        } else if (u < 0x20 || u == 0x7F) {
            out.append("\\u00");
            out.push_back(kHex[u >> 4]);
            out.push_back(kHex[u & 0x0F]);
        } else {
            out.push_back(c);
        }
    }
    out.push_back('"');
    return out;
}

} // namespace afterglow::detail
