// The window's layout: every state fits every size in every look, and the headline keeps its
// place, level with the logo, as the licence changes.
#include "juce_harness.hpp"
#include "screen_probe.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <set>
#include <utility>
#include <vector>

using afterglow::juce_adapter::ActivationComponent;
using afterglow::juce_adapter::Branding;
using afterglow::juce_adapter::forEachScreenState;
using afterglow::juce_adapter::ScreenPreviewOptions;
using afterglow::test::visible;

// Every state at the window's smallest, default and largest sizes, in the neutral themes and a
// branded one: nothing overlaps, falls off the screen or is narrower than its words.
TEST_CASE("layout: every state fits every size, in every look", "[theme][screens]") {
    using afterglow::juce_adapter::ActivationWindow;
    std::vector<std::pair<const char*, Branding>> looks;
    Branding plain;
    plain.trialIncludes = {"Every preset and effect", "Unlimited exports",
                           "Free updates for a year"};
    looks.emplace_back("dark", plain);
    Branding light = plain;
    light.appearance = Branding::Appearance::Light;
    looks.emplace_back("light", light);
    Branding gold = plain;
    gold.accent = juce::Colour(0xFFC9A96E);
    gold.background = juce::Colour(0xFF1C2127);
    gold.fonts.body.family = "Avenir Next";
    looks.emplace_back("gold", gold);
    ScreenPreviewOptions o;
    o.sizes = {{ActivationWindow::kMinWidth, ActivationWindow::kMinHeight},
               {ActivationWindow::kWidth, ActivationWindow::kHeight},
               {ActivationWindow::kMaxWidth, ActivationWindow::kMaxHeight}};
    for (const auto& [lookName, look] : looks) {
        const char* name = lookName;
        forEachScreenState(look, o, [&](const juce::String& state, ActivationComponent& s) {
            INFO(name << ", " << state << ", " << s.getWidth() << " by " << s.getHeight());
            const auto wrong = afterglow::test::misfits(s);
            for (const auto& w : wrong) {
                UNSCOPED_INFO(w);
            }
            CHECK(wrong.empty());
            for (auto* e : visible<juce::TextEditor>(s)) {
                if (e->getText().isNotEmpty()) {
                    continue;
                }
                // A field's example shows whole: its words, indent and border.
                const float needs = afterglow::juce_adapter::detail::compat::textWidth(
                                        e->getFont(), e->getTextToShowWhenEmpty()) +
                                    static_cast<float>(e->getLeftIndent()) + 2.0F;
                INFO(e->getTextToShowWhenEmpty() << " needs " << needs);
                CHECK(needs <= static_cast<float>(e->getWidth()));
            }
        });
    }
}

// The sign-in's three buttons keep to their own room whatever their words' length: a longer
// translation gives up the icons, then takes a second row.
TEST_CASE("layout: the sign-in's buttons make room for longer words", "[screens]") {
    using afterglow::juce_adapter::ActivationWindow;
    using afterglow::juce_adapter::ScreenText;
    bool oneRow = false;
    bool twoRows = false;
    juce::String more;
    for (int extra = 0; extra <= 24; extra += 2, more << "nn") {
        ScreenPreviewOptions o;
        o.sizes = {{ActivationWindow::kMinWidth, ActivationWindow::kMinHeight}};
        o.text = std::make_shared<const ScreenText>(
            ScreenText::Overrides{{"button.copy_link", "Copy link" + more}});
        forEachScreenState(Branding{}, o, [&](const juce::String& state, ActivationComponent& s) {
            if (state != "sign-in") {
                return;
            }
            INFO(extra << " more letters");
            const auto wrong = afterglow::test::misfits(s);
            for (const auto& w : wrong) {
                UNSCOPED_INFO(w);
            }
            CHECK(wrong.empty());
            int copyY = -1;
            int cancelY = -1;
            for (auto* b : visible<juce::TextButton>(s)) {
                if (b->getButtonText().startsWith("Copy link")) {
                    copyY = b->getY();
                } else if (b->getButtonText() == "Cancel") {
                    cancelY = b->getY();
                }
            }
            REQUIRE(copyY >= 0);
            (copyY == cancelY ? oneRow : twoRows) = true;
        });
    }
    CHECK(oneRow);
    CHECK(twoRows);
}

// The headline beside the logo: centred on it alone, or under the product line with the two
// together as tall as the logo (the product line's top is the logo's).
TEST_CASE("layout: the headline sits level with the logo", "[theme][screens]") {
    using afterglow::juce_adapter::TextRole;
    using afterglow::juce_adapter::detail::ScreenLabel;
    Branding named;
    named.productName = "Meridian";
    named.productVersion = "2.1.0";
    for (const auto& [branding, eyebrow] : {std::pair{Branding{}, false}, std::pair{named, true}}) {
        ScreenPreviewOptions o;
        const int full = afterglow::juce_adapter::themeFor(branding).controls.logo;
        const bool withProduct = eyebrow; // a structured binding, which C++17 lambdas can't take
        forEachScreenState(branding, o, [&](const juce::String& state, ActivationComponent& s) {
            const ScreenLabel* headline = nullptr;
            const ScreenLabel* product = nullptr;
            for (auto* c : s.getChildren()) {
                if (auto* l = dynamic_cast<const ScreenLabel*>(c)) {
                    if (l->role() == TextRole::Headline) {
                        headline = l;
                    } else if (l->role() == TextRole::Eyebrow) {
                        product = l;
                    }
                }
            }
            INFO(state << (withProduct ? ", with a product line" : ""));
            REQUIRE(headline != nullptr);
            REQUIRE(product != nullptr);
            CHECK(product->isVisible() == withProduct);
            const int logoTop = product->getY();
            const int logo = s.getWidth() < 500 ? full - 4 : full; // smaller at the smallest
            if (withProduct) {
                CHECK(headline->getY() == product->getBottom());
                CHECK(headline->getBottom() == logoTop + logo);
            } else {
                CHECK(std::abs(headline->getBounds().getCentreY() - (logoTop + logo / 2)) <= 1);
            }
        });
    }
}

// The headline stays put as the licence changes: the same top in every state at a size.
TEST_CASE("layout: the headline is where it was, in every state", "[theme][screens]") {
    using afterglow::juce_adapter::ActivationWindow;
    using afterglow::juce_adapter::detail::ScreenLabel;
    for (const auto& size :
         {std::pair{ActivationWindow::kMinWidth, ActivationWindow::kMinHeight},
          std::pair{ActivationWindow::kWidth, ActivationWindow::kHeight},
          std::pair{ActivationWindow::kMaxWidth, ActivationWindow::kMaxHeight}}) {
        ScreenPreviewOptions o;
        o.sizes = {size};
        std::set<int> tops;
        forEachScreenState(Branding{}, o, [&](const juce::String& state, ActivationComponent& s) {
            int top = -1;
            for (auto* l : visible<ScreenLabel>(s)) {
                if (l->role() == afterglow::juce_adapter::TextRole::Headline) {
                    top = l->getY();
                }
            }
            INFO(state << " at " << size.first << " by " << size.second << ": " << top);
            CHECK(top > 0);
            tops.insert(top);
        });
        INFO(size.first << " by " << size.second);
        CHECK(tops.size() == 1);
    }
}
