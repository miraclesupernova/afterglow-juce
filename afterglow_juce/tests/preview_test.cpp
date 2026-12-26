// The preview tool: every made-up state drawn to a PNG, at each size, with the plugin's
// branding. "[.preview]" writes the full set for a person to look at (AFTERGLOW_PREVIEW_DIR).
#include "juce_harness.hpp"
#include "screen_probe.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <set>

using afterglow::juce_adapter::ActivationComponent;
using afterglow::juce_adapter::Branding;
using afterglow::juce_adapter::forEachScreenState;
using afterglow::juce_adapter::previewScreens;
using afterglow::juce_adapter::ScreenLanguage;
using afterglow::juce_adapter::ScreenPreviewOptions;
using afterglow::juce_adapter::screenPreviewStates;
using afterglow::juce_adapter::ScreenText;

TEST_CASE("preview: one PNG for each state and size, as named", "[preview]") {
    const juce::TemporaryFile scratch;
    const juce::File dir = scratch.getFile();
    ScreenPreviewOptions o;
    o.sizes = {{480, 400}, {600, 520}};
    o.scale = 1.0F;
    o.prefix = "dark-";
    const auto files = previewScreens(Branding{}, dir, o);
    const auto states = screenPreviewStates();
    REQUIRE(states.size() >= 15);
    CHECK(files.size() == states.size() * 2);
    for (const auto& state : states) {
        for (const auto* size : {"480x400", "600x520"}) {
            const auto f = dir.getChildFile("dark-" + state + "-" + size + ".png");
            INFO(f.getFileName());
            REQUIRE(f.existsAsFile());
            const auto image = juce::ImageFileFormat::loadFrom(f);
            CHECK(image.getWidth() ==
                  juce::String(size).upToFirstOccurrenceOf("x", false, false).getIntValue());
        }
    }
    dir.deleteRecursively();
}

TEST_CASE("preview: each state shows what it is named for", "[preview]") {
    ScreenPreviewOptions o;
    o.sizes = {{520, 500}};
    int dressed = 0;
    o.dress = [&dressed](ActivationComponent&) { ++dressed; };
    std::set<juce::String> seen;
    forEachScreenState(Branding{}, o, [&](const juce::String& state, ActivationComponent& s) {
        seen.insert(state);
        INFO(state);
        const auto buttons = afterglow::test::visibleButtonTexts(s);
        if (state == "unlicensed") {
            CHECK(buttons.count("Activate") == 1);
            CHECK(buttons.count("Buy") == 1);
        } else if (state == "trial-tab") {
            CHECK(buttons.count("Start trial") == 1);
        } else if (state == "sign-in") {
            CHECK(buttons.count("Cancel") == 1);
            CHECK(afterglow::test::shows(s, "KQ7-4MX"));
        } else if (state == "licensed") {
            CHECK(buttons.count("Remove from this computer") == 1);
        } else if (state == "remove") {
            CHECK(afterglow::test::findButton(s, "Remove") != nullptr); // the sheet's
        } else if (state == "expired") {
            CHECK(buttons.count("Renew") == 1);
        } else if (state == "update") {
            CHECK(buttons.count("Download 1.4.0") == 1);
        } else if (state == "notice") {
            CHECK(afterglow::test::shows(s, "Your licence changed"));
        } else if (state == "refused") {
            CHECK(afterglow::test::shows(s, "That serial"));
        } else if (state == "other-serial" || state == "trial-serial") {
            CHECK(buttons.count("Activate") == 1); // the Activate tab, not the state's screen
            CHECK(buttons.count("Sign in with your account") == 1);
        }
    });
    CHECK(static_cast<int>(seen.size()) == screenPreviewStates().size());
    CHECK(dressed == screenPreviewStates().size());
}

namespace {

/// A plugin's square logo: a "K" on its accent, as a seller would give one.
std::shared_ptr<const juce::Drawable> squareLogo() {
    const juce::String svg(
        R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="44" height="44" viewBox="0 0 44 44">)svg"
        R"svg(<rect width="44" height="44" rx="8" fill="#C9A96E"/>)svg"
        R"svg(<g transform="translate(9 9)" fill="none" stroke="#1C2127" stroke-width="2.4" )svg"
        R"svg(stroke-linecap="round" stroke-linejoin="round" >)svg"
        R"svg(<g transform="scale(1.0833)"><path d="M7 4v16"/><path d="M18 4 7 13.5"/>)svg"
        R"svg(<path d="M11 10.5 18 20"/></g></g></svg>)svg");
    return std::shared_ptr<const juce::Drawable>(
        juce::Drawable::createFromImageData(svg.toRawUTF8(), svg.getNumBytesAsUTF8()).release());
}

} // namespace

// Not run by default: writes every state in the neutral dark and light themes and a plugin's
// (an accent, a background, its own typeface and logo), for a person to look at.
// AFTERGLOW_PREVIEW_DIR=/some/folder afterglow_juce_tests "[.preview]"
// The dark and gold sets are drawn in each of the SDK's languages too ("de-dark-", "ja-gold-").
TEST_CASE("preview: the full set, for a person", "[.preview]") {
    const char* dir = std::getenv("AFTERGLOW_PREVIEW_DIR");
    if (dir == nullptr) {
        SKIP("AFTERGLOW_PREVIEW_DIR is not set");
    }
    for (const juce::String look : {"dark", "light", "gold"}) {
        Branding b;
        b.appearance = look == "light" ? Branding::Appearance::Light : Branding::Appearance::Dark;
        b.productName = "Meridian";
        b.productVersion = "1.3.2";
        b.trialIncludes = {"Every feature and preset, for 14 days", "No card or account needed",
                           "Your sounds and settings carry over when you buy"};
        if (look == "gold") {
            b.accent = juce::Colour(0xFFC9A96E);
            b.background = juce::Colour(0xFF1C2127);
            b.fonts.body.family = "Avenir Next";
            b.logo = squareLogo();
        }
        ScreenPreviewOptions o;
        o.prefix = look + "-";
        CHECK(!previewScreens(b, juce::File(dir), o).isEmpty());
        if (look == "light") {
            continue;
        }
        for (const auto& [prefix, language] : {std::pair{"de-", ScreenLanguage::German},
                                               std::pair{"ja-", ScreenLanguage::Japanese}}) {
            o.prefix = prefix + look + "-";
            o.text = ScreenText::in(language);
            CHECK(!previewScreens(b, juce::File(dir), o).isEmpty());
        }
    }
}
