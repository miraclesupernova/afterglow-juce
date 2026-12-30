// The activation fields: how much they take, and what they say of a longer paste.
#include "juce_harness.hpp"
#include "screen_probe.hpp"

#include <catch2/catch_test_macros.hpp>
#include <initializer_list>

using afterglow::juce_adapter::ActivationComponent;
using afterglow::juce_adapter::ActivationWindow;
using afterglow::juce_adapter::Branding;
using afterglow::juce_adapter::forEachScreenState;
using afterglow::juce_adapter::ScreenLanguage;
using afterglow::juce_adapter::ScreenPreviewOptions;
using afterglow::juce_adapter::ScreenText;
using namespace afterglow::test;

namespace {

/// The state's screens at the window's smallest size, in one language.
void inLanguage(ScreenLanguage language, const char* wanted,
                const std::function<void(ActivationComponent&)>& check) {
    ScreenPreviewOptions o;
    o.sizes = {{ActivationWindow::kMinWidth, ActivationWindow::kMinHeight}};
    o.text = ScreenText::in(language);
    forEachScreenState(Branding{}, o, [&](const juce::String& state, ActivationComponent& s) {
        if (state == wanted) {
            check(s);
        }
    });
}

juce::TextEditor& field(ActivationComponent& s) {
    const auto fields = visible<juce::TextEditor>(s);
    REQUIRE(fields.size() == 1);
    return *fields.front();
}

/// Text as a paste brings it, and the message about the change delivered.
void paste(juce::TextEditor& e, const juce::String& text) {
    e.insertTextAtCaret(text);
    bool delivered = false; // after the field's own message, which was posted first
    juce::MessageManager::callAsync([&delivered] { delivered = true; });
    REQUIRE(waitFor([&] { return delivered; }));
}

} // namespace

// Laying out a 200,000-character paste held the host's message thread for most of a minute.
TEST_CASE("fields: a serial takes what the server does, and says when a paste was cut",
          "[screens][fields]") {
    inLanguage(ScreenLanguage::English, "unlicensed", [](ActivationComponent& s) {
        auto& serial = field(s);
        const juce::String longest = juce::String::repeatedString("K", 128);
        paste(serial, longest); // an earlier system's own keys may be this long
        CHECK(serial.getText() == longest);
        CHECK(shows(s, "Your serial is in your order email."));
        serial.selectAll();
        paste(serial, juce::String::repeatedString("K", 200'000));
        CHECK(serial.getText() == longest);
        CHECK(shows(s, "That is too long: only the first 128 characters are here."));
        serial.selectAll();
        paste(serial, "AGW");
        CHECK(shows(s, "Your serial is in your order email."));
    });
}

TEST_CASE("fields: the trial's email takes the longest address", "[screens][fields]") {
    inLanguage(ScreenLanguage::English, "trial-tab", [](ActivationComponent& s) {
        auto& email = field(s);
        paste(email, juce::String::repeatedString("a", 254));
        CHECK(email.getText().length() == 254);
        CHECK_FALSE(shows(s, "That is too long"));
        paste(email, "b");
        CHECK(email.getText().length() == 254);
        CHECK(shows(s, "That is too long: only the first 254 characters are here."));
        email.setText("you@example.com", true);
        waitFor([] { return false; }, 200);
        CHECK_FALSE(shows(s, "That is too long"));
    });
}

TEST_CASE("fields: the words about a cut paste fit in every language", "[screens][fields]") {
    for (const auto language :
         {ScreenLanguage::English, ScreenLanguage::German, ScreenLanguage::Japanese}) {
        for (const char* state : {"unlicensed", "trial-tab"}) {
            inLanguage(language, state, [&](ActivationComponent& s) {
                paste(field(s), juce::String::repeatedString("a", 300));
                INFO(state << " " << static_cast<int>(language));
                const auto wrong = misfits(s);
                for (const auto& w : wrong) {
                    UNSCOPED_INFO(w);
                }
                CHECK(wrong.empty());
            });
        }
    }
}
