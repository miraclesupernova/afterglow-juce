/// @file ScreenText.h
/// The words of the activation screens and the feedback form. They speak the computer's language
/// when it is English, German or Japanese, and English otherwise; a plugin can fix the language
/// for all its windows:
///
///     ScreenText::setDefaultLanguage(ScreenLanguage::English); // before the first window
///
/// Every message has an ID (ScreenTextCatalogue.h), and a plugin's own text overrides messages
/// by ID, on top of English or of another of the SDK's languages:
///
///     auto text = std::make_shared<const ScreenText>(ScreenText::Overrides{
///         {"headline.unlicensed", "Auf diesem Computer nicht aktiviert"},
///         {"headline.trial_days", "Testversion: {days_left}"},
///     });
///     jassert(text->problems().isEmpty()); // or check it in the plugin's own tests
///
/// Give text beyond ASCII as UTF-8 (juce::String::fromUTF8, or a UTF-8 file): JUCE reads a
/// plain string literal as ASCII.
///     activation.setText(text);
#pragma once

#include "ScreenTextCatalogue.h"

#include <initializer_list>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace afterglow::juce_adapter {

/// A message of the screens, named for the SDK's own code. Translations use the IDs.
enum class Msg : int {
#define AFTERGLOW_MSG_NAME(name, id, english) name,
    AFTERGLOW_SCREEN_TEXT(AFTERGLOW_MSG_NAME)
#undef AFTERGLOW_MSG_NAME
};

// The screens find a month's name by adding to Month1.
static_assert(static_cast<int>(Msg::Month12) - static_cast<int>(Msg::Month1) == 11,
              "the months are twelve messages in order");

/// A language the SDK has every message in.
enum class ScreenLanguage { English, German, Japanese };

/// The language for a tag such as "de-AT", "ja_JP" or "fr": English for one the SDK has not.
ScreenLanguage screenLanguageFor(const juce::String& tag);

/// The screens' words: one of the SDK's languages, with a plugin's overrides on top. Immutable
/// once made, so one can be shared by every screen of the plugin.
class ScreenText {
  public:
    /// A message's ID and its English text.
    struct Entry {
        std::string_view id;
        std::string_view english;
    };
    /// Message ID to the text to show instead of the English.
    using Overrides = std::map<std::string, juce::String>;
    /// A placeholder's name and the value to put in its place.
    using Args = std::initializer_list<std::pair<std::string_view, juce::String>>;

    /// English.
    ScreenText();
    /// English, with each override that fits in place of its message. One that doesn't, an
    /// unknown ID, an empty text, or other placeholders than the English text's, is left out
    /// and listed in problems(): the screen shows English there rather than a broken sentence.
    explicit ScreenText(std::initializer_list<Overrides::value_type> overrides);
    /// The same from an Overrides made elsewhere. A template, which braces never choose: a plain
    /// constructor would take {"id", "words"} for a pair of iterators, and compilers disagree on
    /// whether that makes ScreenText({{"id", "words"}}) ambiguous.
    template <typename Map, std::enable_if_t<std::is_same_v<Map, Overrides>, int> = 0>
    explicit ScreenText(const Map& overrides) : ScreenText(ScreenLanguage::English, overrides) {}
    /// As above, on top of language's words rather than the English.
    ScreenText(ScreenLanguage language, const Overrides& overrides);

    /// The English text, shared.
    static const ScreenText& english();
    /// The SDK's text in language, shared: give it to setText() to fix one window's language.
    static std::shared_ptr<const ScreenText> in(ScreenLanguage language);
    /// What a window without a text of its own shows: the default language's.
    static const ScreenText& standard();
    /// The language of every window without a text of its own, in this plugin binary: the
    /// computer's until this sets one, and again after an empty value. Call it before making
    /// the windows: one already open keeps its words until its next setText(). Message thread.
    static void setDefaultLanguage(std::optional<ScreenLanguage> language);
    /// Every message, in a fixed order: the template to give a translator.
    static const std::vector<Entry>& catalogue();

    /// The overrides left out, each with its ID and why. Empty when all were used.
    const juce::StringArray& problems() const noexcept { return problems_; }

    /// The message's text, its placeholders filled from args. A placeholder without a value
    /// stays as written.
    juce::String operator()(Msg message, Args args = {}) const;

    /// Any message has Japanese kana, whoever translated it: the windows then draw in the
    /// system's Japanese typeface (SkinLookAndFeel::setJapanese).
    bool japanese() const noexcept { return japanese_; }

  private:
    void apply(const Overrides& overrides);
    std::vector<juce::String> text_;
    juce::StringArray problems_;
    bool japanese_ = false;
};

/// The {names} a text holds, sorted. A brace that doesn't enclose a lower_case name is text.
std::vector<std::string> placeholders(const juce::String& text);

} // namespace afterglow::juce_adapter
