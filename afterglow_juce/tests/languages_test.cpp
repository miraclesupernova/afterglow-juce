// The SDK's own languages: every message has its German and Japanese, the computer's language
// or the plugin picks one, and the words fit the screens and draw in the system's typefaces.
#include "feedback_server.hpp"
#include "juce_harness.hpp"
#include "screen_probe.hpp"

#include <catch2/catch_test_macros.hpp>
#include <set>
#include <string>
#include <vector>

using namespace afterglow::juce_adapter;
using afterglow::test::cutOff;
using afterglow::test::FeedbackServer;
using afterglow::test::findButton;
using afterglow::test::misfits;

namespace {

constexpr ScreenLanguage kTranslated[] = {ScreenLanguage::German, ScreenLanguage::Japanese};

const char* nameOf(ScreenLanguage l) {
    return l == ScreenLanguage::German     ? "German"
           : l == ScreenLanguage::Japanese ? "Japanese"
                                           : "English";
}

/// Puts the tests' English back, however a test ends.
struct RestoreDefault {
    RestoreDefault() = default;
    ~RestoreDefault() { ScreenText::setDefaultLanguage(ScreenLanguage::English); }
    RestoreDefault(const RestoreDefault&) = delete;
    RestoreDefault& operator=(const RestoreDefault&) = delete;
};

/// The words between each open and close in text.
std::vector<juce::String> quoted(const juce::String& text, juce::juce_wchar open,
                                 juce::juce_wchar close) {
    std::vector<juce::String> out;
    for (int at = text.indexOfChar(open); at >= 0; at = text.indexOfChar(at + 1, open)) {
        const int end = text.indexOfChar(at, close);
        REQUIRE(end > at);
        out.push_back(text.substring(at + 1, end));
    }
    return out;
}

void checkFits(juce::Component& c) {
    auto wrong = misfits(c);
    for (const auto& cut : cutOff(c)) {
        wrong.push_back(cut);
    }
    for (const auto& w : wrong) {
        UNSCOPED_INFO(w);
    }
    CHECK(wrong.empty());
}

} // namespace

// A new message fails here until both files have its text.
TEST_CASE("languages: every message is translated", "[text]") {
    // The same in both on purpose. Add a message here only when its translation is the English.
    const std::set<std::string_view> german{
        "month.8",       "month.11",         "format.time",     "format.then", "caption.updates",
        "format.joined", "badge.powered_by", "eyebrow.version", "tab.offline", "month.4"};
    const std::set<std::string_view> japanese{"format.time", "format.date_time", "format.joined",
                                              "badge.powered_by"};
    const auto& entries = ScreenText::catalogue();
    for (const auto language : kTranslated) {
        const ScreenText text(language, {});
        INFO(nameOf(language) << ": " << text.problems().joinIntoString("\n"));
        CHECK(text.problems().isEmpty()); // no unknown ID, no placeholder lost
        const auto& same = language == ScreenLanguage::German ? german : japanese;
        for (std::size_t i = 0; i < entries.size(); ++i) {
            INFO(entries[i].id << " has no text of its own in " << nameOf(language));
            CHECK((same.count(entries[i].id) == 1 ||
                   text(static_cast<Msg>(i)) != ScreenText::english()(static_cast<Msg>(i))));
        }
    }
}

// "Choose Check now": a sentence that names a button names it as the button does.
TEST_CASE("languages: sentences name buttons by their words", "[text]") {
    const auto& entries = ScreenText::catalogue();
    for (const auto language : kTranslated) {
        const auto text = ScreenText::in(language);
        const bool german = language == ScreenLanguage::German;
        std::set<juce::String> buttons;
        for (std::size_t i = 0; i < entries.size(); ++i) {
            if (entries[i].id.substr(0, 7) == "button.") {
                buttons.insert((*text)(static_cast<Msg>(i)));
            }
        }
        int named = 0;
        for (std::size_t i = 0; i < entries.size(); ++i) {
            const auto words = (*text)(static_cast<Msg>(i));
            for (const auto& name :
                 quoted(words, german ? 0x201E : 0x300C, german ? 0x201C : 0x300D)) {
                if (name != "{file}") {
                    INFO(entries[i].id << " names " << name);
                    CHECK(buttons.count(name) == 1);
                    ++named;
                }
            }
        }
        CHECK(named == 7);
    }
}

TEST_CASE("languages: a system language's tag", "[text]") {
    CHECK(screenLanguageFor("de") == ScreenLanguage::German);
    CHECK(screenLanguageFor("de-AT") == ScreenLanguage::German);
    CHECK(screenLanguageFor("DE_ch") == ScreenLanguage::German);
    CHECK(screenLanguageFor("ja-JP") == ScreenLanguage::Japanese);
    CHECK(screenLanguageFor("en-GB") == ScreenLanguage::English);
    CHECK(screenLanguageFor("fr") == ScreenLanguage::English);
    CHECK(screenLanguageFor("den") == ScreenLanguage::English); // Slavey, not German
    CHECK(screenLanguageFor("") == ScreenLanguage::English);
}

TEST_CASE("languages: the default, the plugin's choice and a window's own", "[text][screens]") {
    const RestoreDefault restore;
    LicenseController controller([] { return std::unique_ptr<Backend>(); });
    const auto activate = [&controller](std::shared_ptr<const ScreenText> own) {
        ActivationComponent screens(controller);
        if (own) {
            screens.setText(std::move(own));
        }
        return findButton(screens, "Aktivieren") != nullptr;
    };
    ScreenText::setDefaultLanguage(ScreenLanguage::German);
    CHECK(activate(nullptr));
    CHECK_FALSE(activate(ScreenText::in(ScreenLanguage::English)));
    ScreenText::setDefaultLanguage(ScreenLanguage::English);
    CHECK_FALSE(activate(nullptr));
    // The computer's own, once nothing is chosen.
    ScreenText::setDefaultLanguage({});
    const auto computers = screenLanguageFor(juce::SystemStats::getDisplayLanguage());
    CHECK(&ScreenText::standard() == ScreenText::in(computers).get());

    // A plugin's words go on top of the language it names; alone, on top of English.
    const ScreenText own(ScreenLanguage::German, {{"button.buy", "In den Shop"}});
    CHECK(own(Msg::ButtonBuy) == "In den Shop");
    CHECK(own(Msg::ButtonActivate) == "Aktivieren");
    CHECK(ScreenText({{"button.buy", "Get it"}})(Msg::ButtonActivate) == "Activate");
    // One that doesn't fit falls back to the language, not to English.
    const ScreenText broken(ScreenLanguage::German, {{"headline.trial_days", "Test"}});
    CHECK(broken.problems().size() == 1);
    CHECK(broken(Msg::HeadlineTrialDays) == "Testversion: {days_left}");
}

TEST_CASE("languages: dates in each language's order", "[text]") {
    const std::int64_t noon = juce::Time(2026, 11, 9, 12, 5).toMilliseconds() / 1000;
    CHECK(formatDateTime(noon, *ScreenText::in(ScreenLanguage::German)) == "9. Dez. 2026, 12:05");
    CHECK(formatDateTime(noon, *ScreenText::in(ScreenLanguage::Japanese)) ==
          juce::String::fromUTF8("2026\xE5\xB9\xB4"
                                 "12\xE6\x9C\x88"
                                 "9\xE6\x97\xA5 12:05"));
}

TEST_CASE("languages: every state fits, in every language", "[text][screens]") {
    Branding named;
    named.productName = "Meridian";
    named.productVersion = "2.1.0";
    Branding own = named;
    own.fonts.body.family = "Avenir Next"; // no kana of its own
    ScreenPreviewOptions o;
    o.sizes = {{ActivationWindow::kMinWidth, ActivationWindow::kMinHeight},
               {ActivationWindow::kWidth, ActivationWindow::kHeight}};
    for (const auto language : kTranslated) {
        o.text = ScreenText::in(language);
        for (const auto& look : {named, own}) {
            forEachScreenState(look, o, [&](const juce::String& state, ActivationComponent& s) {
                INFO(nameOf(language)
                     << ", " << state << ", " << s.getWidth() << " by " << s.getHeight());
                checkFits(s);
            });
        }
    }
}

TEST_CASE("languages: the feedback form fits, in every language", "[text][feedback][screens]") {
    for (const auto language : kTranslated) {
        for (const int status : {0, 202, 403, 422, 429}) {
            for (const auto& [w, h] :
                 {std::pair{FeedbackComponent::kMinWidth, FeedbackComponent::kMinHeight},
                  std::pair{FeedbackComponent::kWidth, FeedbackComponent::kHeight}}) {
                FeedbackServer server;
                server.answers = {{status, ""}};
                FeedbackOutbox outbox(server.ports());
                FeedbackComponent form(outbox);
                form.setText(ScreenText::in(language));
                form.setSize(w, h);
                INFO(nameOf(language) << ", " << status << ", " << w << " by " << h);
                checkFits(form);
                outbox.setDraft({FeedbackOutbox::Kind::Bug, "Hello", "mira@example.com"});
                outbox.send();
                outbox.finishNow();
                checkFits(form);
                afterglow::test::snapshot(form, ("feedback-" + juce::String(nameOf(language)) +
                                                 "-" + juce::String(status) + "-" + juce::String(w))
                                                    .toRawUTF8());
            }
        }
    }
}

// The plugin's typeface is kept when it has kana, and gives way as a whole when it hasn't.
TEST_CASE("languages: a plugin's typeface in Japanese", "[text][theme]") {
    const auto family = [](const juce::String& own, bool japanese) {
        Branding b;
        b.fonts.body.family = own;
        SkinLookAndFeel skin(b);
        skin.setJapanese(japanese);
        return skin.font(TextRole::Body).getTypefacePtr()->getName();
    };
#if JUCE_MAC && JUCE_VERSION >= 0x080000
    CHECK(family("Avenir Next", false) == "Avenir Next");
    CHECK(family("Avenir Next", true) == "Hiragino Sans");
    CHECK(family("Hiragino Mincho ProN", true) == "Hiragino Mincho ProN");
#else
    CHECK(family("Avenir Next", true).isNotEmpty());
#endif
}

// Missing characters all draw as the same box, or as nothing.
TEST_CASE("languages: Japanese draws in a typeface that has it", "[text][theme]") {
    CHECK(ScreenText::in(ScreenLanguage::Japanese)->japanese());
    CHECK_FALSE(ScreenText::in(ScreenLanguage::German)->japanese());
    Branding own;
    own.fonts.body.family = "Avenir Next";
    for (const auto& look : {Branding{}, own}) {
        SkinLookAndFeel skin(look);
        skin.setJapanese(true);
        for (const auto role : {TextRole::Body, TextRole::Headline, TextRole::Caption}) {
            std::set<std::string> drawn;
            const auto characters = juce::String::fromUTF8("\xE3\x81\x82\xE3\x82\xA2"
                                                           "\xE8\xAA\x8D\xE8\xA8\xBC");
            for (const auto c : characters) {
                juce::Image image(juce::Image::ARGB, 40, 40, true);
                { // Direct2D, on Windows, draws into the image only once the Graphics is gone
                    juce::Graphics g(image);
                    g.setColour(juce::Colours::white);
                    g.setFont(skin.font(role));
                    g.drawText(juce::String::charToString(c), image.getBounds(),
                               juce::Justification::centred, false);
                }
                std::string pixels;
                bool blank = true;
                for (int i = 0; i < 1600; ++i) {
                    const auto alpha = image.getPixelAt(i % 40, i / 40).getAlpha();
                    blank = blank && alpha == 0;
                    pixels.push_back(static_cast<char>(alpha));
                }
                CHECK_FALSE(blank);
                drawn.insert(pixels);
            }
#if !JUCE_LINUX // a build machine may have no Japanese font at all
            CHECK(drawn.size() == 4);
#endif
        }
    }
}

// The refused serial's screen has room for three lines at the window's smallest: any refusal
// or failure must keep to them, in every language. (request-saved, longer, is a state above.)
TEST_CASE("languages: an outcome's words keep to their room", "[text][screens]") {
    constexpr int kRoom = 370; // the smallest window's column, less the message's icon
    const auto& entries = ScreenText::catalogue();
    for (const auto language :
         {ScreenLanguage::English, ScreenLanguage::German, ScreenLanguage::Japanese}) {
        const auto text = ScreenText::in(language);
        LicenseController controller([] { return std::unique_ptr<Backend>(); });
        ActivationComponent screens(controller);
        screens.setText(text);
        detail::ScreenLabel label(TextRole::Caption);
        screens.addAndMakeVisible(label); // in the window's skin
        for (std::size_t i = 0; i < entries.size(); ++i) {
            if (entries[i].id.substr(0, 8) != "outcome." ||
                entries[i].id == "outcome.request_saved") {
                continue;
            }
            label.setWords((*text)(static_cast<Msg>(i), {{"code", "INVALID_PRODUCT_ID"}}));
            INFO(nameOf(language) << " " << entries[i].id);
            CHECK(label.heightFor(kRoom) <= 3 * SkinLookAndFeel::lineHeight(TextRole::Caption));
        }
    }
}
