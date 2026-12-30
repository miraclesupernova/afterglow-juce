// ScreenText: the screens' words and their translation. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter::detail {

/// A message in one of the SDK's languages. u8 literals are char in C++17 and char8_t in C++20,
/// and a plugin may build with either.
using Utf8 = std::decay_t<decltype(u8"a"[0])>;
struct Translated {
    const char* id;
    const Utf8* text;
};

} // namespace afterglow::juce_adapter::detail

#include "ScreenTextGerman.h"
#include "ScreenTextJapanese.h"

namespace afterglow::juce_adapter {
namespace {

// The translations' files are read as UTF-8 (see their first lines): "ä" is two bytes.
static_assert(sizeof(detail::kGermanText[2].text[0]) == 1 &&
                  static_cast<unsigned char>(detail::kGermanText[2].text[1]) == 0xC3 &&
                  static_cast<unsigned char>(detail::kGermanText[2].text[2]) == 0xA4 &&
                  static_cast<unsigned char>(detail::kGermanText[2].text[3]) == 'r',
              "ScreenTextGerman.h and ScreenTextJapanese.h must keep their byte order mark");

juce::String fromUtf8(const detail::Utf8* text) {
    return juce::String::fromUTF8(reinterpret_cast<const char*>(text));
}

ScreenText::Overrides translation(ScreenLanguage language) {
    ScreenText::Overrides out;
    const auto add = [&out](const auto& texts) {
        for (const auto& t : texts) {
            out.emplace(t.id, fromUtf8(t.text));
        }
    };
    switch (language) {
    case ScreenLanguage::English:
        break; // the catalogue's own
    case ScreenLanguage::German:
        add(detail::kGermanText);
        break;
    case ScreenLanguage::Japanese:
        add(detail::kJapaneseText);
        break;
    }
    return out;
}

bool hasKana(const juce::String& text) {
    for (auto c = text.getCharPointer(); !c.isEmpty(); ++c) {
        if (*c >= 0x3041 && *c <= 0x30FF) {
            return true;
        }
    }
    return false;
}

/// setDefaultLanguage()'s, for the message thread.
std::optional<ScreenLanguage>& chosenLanguage() {
    static std::optional<ScreenLanguage> chosen;
    return chosen;
}

bool nameChar(juce::juce_wchar c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
}

/// The length of the {name} starting at text[i] (both braces), or 0 if none starts there.
int placeholderAt(const juce::String& text, int i) {
    if (text[i] != '{') {
        return 0;
    }
    int j = i + 1;
    while (j < text.length() && nameChar(text[j])) {
        ++j;
    }
    return j > i + 1 && j < text.length() && text[j] == '}' ? j - i + 1 : 0;
}

} // namespace

std::vector<std::string> placeholders(const juce::String& text) {
    std::vector<std::string> names;
    for (int i = 0; i < text.length(); ++i) {
        if (const int n = placeholderAt(text, i); n > 0) {
            names.push_back(text.substring(i + 1, i + n - 1).toStdString());
            i += n - 1;
        }
    }
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    return names;
}

const std::vector<ScreenText::Entry>& ScreenText::catalogue() {
    static const std::vector<Entry> entries{
#define AFTERGLOW_MSG_ENTRY(name, id, english) {id, english},
        AFTERGLOW_SCREEN_TEXT(AFTERGLOW_MSG_ENTRY)
#undef AFTERGLOW_MSG_ENTRY
    };
    return entries;
}

ScreenText::ScreenText() {
    for (const auto& e : catalogue()) {
        text_.push_back(
            juce::String::fromUTF8(e.english.data(), static_cast<int>(e.english.size())));
    }
}

ScreenText::ScreenText(std::initializer_list<Overrides::value_type> overrides)
    : ScreenText(ScreenLanguage::English, Overrides(overrides)) {}

ScreenText::ScreenText(ScreenLanguage language, const Overrides& overrides) : ScreenText() {
    apply(translation(language));
    apply(overrides);
    japanese_ = std::any_of(text_.begin(), text_.end(), hasKana);
}

void ScreenText::apply(const Overrides& overrides) {
    std::map<std::string_view, std::size_t> index;
    for (std::size_t i = 0; i < catalogue().size(); ++i) {
        index.emplace(catalogue()[i].id, i);
    }
    for (const auto& [id, text] : overrides) {
        const auto at = index.find(id);
        if (at == index.end()) {
            problems_.add(juce::String(id) + ": no such message");
            continue;
        }
        const auto& entry = catalogue()[at->second].english;
        const auto original = juce::String::fromUTF8(entry.data(), static_cast<int>(entry.size()));
        if (text.trim().isEmpty()) { // an entry a translation file left empty
            problems_.add(juce::String(id) + ": empty");
        } else if (placeholders(text) != placeholders(original)) {
            problems_.add(juce::String(id) + ": the placeholders must be those of \"" + original +
                          "\"");
        } else {
            text_[at->second] = text;
        }
    }
}

const ScreenText& ScreenText::english() {
    static const ScreenText text;
    return text;
}

std::shared_ptr<const ScreenText> ScreenText::in(ScreenLanguage language) {
    switch (language) {
    case ScreenLanguage::German: {
        static const auto german =
            std::make_shared<const ScreenText>(ScreenLanguage::German, Overrides{});
        return german;
    }
    case ScreenLanguage::Japanese: {
        static const auto japanese =
            std::make_shared<const ScreenText>(ScreenLanguage::Japanese, Overrides{});
        return japanese;
    }
    case ScreenLanguage::English:
        break;
    }
    static const auto english = std::make_shared<const ScreenText>();
    return english;
}

ScreenLanguage screenLanguageFor(const juce::String& tag) {
    const auto language = tag.trim().toLowerCase().replaceCharacter('_', '-').upToFirstOccurrenceOf(
        "-", false, false);
    return language == "de"   ? ScreenLanguage::German
           : language == "ja" ? ScreenLanguage::Japanese
                              : ScreenLanguage::English;
}

const ScreenText& ScreenText::standard() {
    static const ScreenLanguage computers = [] {
        const auto theirs = screenLanguageFor(juce::SystemStats::getDisplayLanguage());
#if JUCE_LINUX && JUCE_MAJOR_VERSION < 8
        // JUCE 7 breaks lines only at spaces there, and Japanese has none: sentences would run
        // out of the window. A seller can still choose it.
        if (theirs == ScreenLanguage::Japanese) {
            return ScreenLanguage::English;
        }
#endif
        return theirs;
    }();
    return *in(chosenLanguage().value_or(computers));
}

void ScreenText::setDefaultLanguage(std::optional<ScreenLanguage> language) {
    chosenLanguage() = language;
}

juce::String ScreenText::operator()(Msg message, Args args) const {
    const juce::String& text = text_[static_cast<std::size_t>(message)];
    if (args.size() == 0) {
        return text;
    }
    juce::String out;
    int copied = 0;
    for (int i = 0; i < text.length(); ++i) {
        const int n = placeholderAt(text, i);
        if (n == 0) {
            continue;
        }
        const auto name = text.substring(i + 1, i + n - 1).toStdString();
        for (const auto& [key, value] : args) {
            if (key == name) {
                out << text.substring(copied, i) << value;
                copied = i + n;
                break;
            }
        }
        i += n - 1;
    }
    return out + text.substring(copied);
}

} // namespace afterglow::juce_adapter
