// The licence window's ways out: from every state in which the plugin can't play, a serial,
// signing in and the licence files are reachable; the links to the Activate tab land there.
#include "juce_harness.hpp"
#include "screen_probe.hpp"

#include <catch2/catch_test_macros.hpp>
#include <functional>
#include <set>

using afterglow::juce_adapter::ActivationComponent;
using afterglow::juce_adapter::Branding;
using afterglow::juce_adapter::forEachScreenState;
using afterglow::juce_adapter::ScreenPreviewOptions;
using namespace afterglow::test;

namespace {

/// The serial field, if it shows.
juce::TextEditor* serialField(juce::Component& s) {
    for (auto* child : s.getChildren()) {
        if (auto* e = dynamic_cast<juce::TextEditor*>(child);
            e != nullptr && e->isVisible() && e->getTitle().startsWith("Serial")) {
            return e;
        }
    }
    return nullptr;
}

/// The screens in one made-up state, handed to check.
void inState(const char* wanted, const std::function<void(ActivationComponent&)>& check) {
    ScreenPreviewOptions o;
    o.sizes = {{520, 500}};
    bool seen = false;
    forEachScreenState(Branding{}, o, [&](const juce::String& state, ActivationComponent& s) {
        if (state == wanted) {
            seen = true;
            check(s);
        }
    });
    REQUIRE(seen);
}

/// Follows the screen's link or button to the Activate tab, if it shows one.
void goToActivate(juce::Component& s) {
    for (const auto* words : {"Use a different serial", "Activate with your serial"}) {
        if (auto* b = findButton(s, words)) {
            b->onClick();
            return;
        }
    }
}

} // namespace

// 0.9.1 offered a serial, signing in and the offline files in every state that wasn't
// activated. Each state the plugin can't play in (not activated, expired however it expired,
// revoked, without a floating seat) keeps all three a step away.
TEST_CASE("routes: every state that can't play reaches a serial, sign-in and the files",
          "[screens][routes]") {
    const std::set<juce::String> cantPlay{
        "unlicensed",    "refused",      "expired", "trial-ended", "subscription-lapsed",
        "trial-offline", "clock-behind", "revoked", "no-seat",     "seat-given-back"};
    std::set<juce::String> seen;
    ScreenPreviewOptions o;
    o.sizes = {{520, 500}};
    forEachScreenState(Branding{}, o, [&](const juce::String& state, ActivationComponent& s) {
        if (cantPlay.count(state) == 0) {
            return;
        }
        seen.insert(state);
        INFO(state);
        if (serialField(s) == nullptr) {
            goToActivate(s);
        }
        CHECK(serialField(s) != nullptr);
        CHECK(findButton(s, "Sign in with your account") != nullptr);
        CHECK(tabNames(s).contains("Offline"));
        if (!tabNames(s).contains("Offline")) {
            return;
        }
        pickTab(s, "Offline");
        CHECK(findButton(s, "Save request file...") != nullptr);
        CHECK(findButton(s, "Load licence file...") != nullptr);
    });
    CHECK(seen == cantPlay);
}

// "Activate with your serial" under a trial's card goes to the Activate tab, as the design's
// trial screen says; Esc, from the window or from the serial field, comes back.
TEST_CASE("routes: a trial's serial link opens the Activate tab, Esc comes back",
          "[screens][routes]") {
    inState("trial", [](ActivationComponent& s) {
        REQUIRE(serialField(s) == nullptr);
        REQUIRE(findButton(s, "Activate with your serial") != nullptr);
        findButton(s, "Activate with your serial")->onClick();
        CHECK(serialField(s) != nullptr);
        CHECK(tabNames(s) == juce::StringArray{"Activate", "Offline"});
        CHECK(findButton(s, "Sign in with your account") != nullptr);
        CHECK(s.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)));
        CHECK(serialField(s) == nullptr);
        REQUIRE(findButton(s, "Activate with your serial") != nullptr);

        findButton(s, "Activate with your serial")->onClick();
        auto* field = serialField(s);
        REQUIRE(field != nullptr);
        // The field keeps Esc from the window (JUCE's text editors do): it goes back itself.
        REQUIRE(field->onEscapeKey != nullptr);
        field->onEscapeKey();
        CHECK(serialField(s) == nullptr);
        CHECK(findButton(s, "Activate with your serial") != nullptr);
    });
}

// "Use a different serial" always lands on the Activate tab with its field, whichever tab
// the customer last picked.
TEST_CASE("routes: another serial always starts on the Activate tab", "[screens][routes]") {
    inState("revoked", [](ActivationComponent& s) {
        REQUIRE(findButton(s, "Use a different serial") != nullptr);
        findButton(s, "Use a different serial")->onClick();
        pickTab(s, "Offline");
        CHECK(serialField(s) == nullptr);
        CHECK(s.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)));
        REQUIRE(findButton(s, "Use a different serial") != nullptr);
        findButton(s, "Use a different serial")->onClick();
        CHECK(serialField(s) != nullptr);
        CHECK(findButton(s, "Sign in with your account") != nullptr);
    });
}

// The server has no trial for the product: the Free trial tab goes, and the window shows the
// Activate tab, not whichever tab took the trial's place.
TEST_CASE("routes: a tab that goes away leaves the window on Activate", "[screens][routes]") {
    using afterglow::LicenseState;
    using afterglow::juce_adapter::LicenseController;
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    api.trialOffered = false;
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, machine, api); });
    ActivationComponent screens(controller);
    screens.setSize(520, 500);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    REQUIRE(waitFor([&] { return tabNames(screens).contains("Free trial"); }));
    pickTab(screens, "Free trial");
    button(screens, "Start trial").onClick();
    REQUIRE(waitFor([&] { return !controller.view().trialOffered; }));
    CHECK(waitFor([&] { return tabNames(screens) == juce::StringArray{"Activate", "Offline"}; }));
    CHECK(serialField(screens) != nullptr);
    CHECK(findButton(screens, "Save request file...") == nullptr);
}

// The sign-in code is read letter by letter, not as a word; the words on screen stay the code.
TEST_CASE("a11y: the sign-in code is spelled out for a screen reader", "[screens][a11y]") {
    inState("sign-in", [](ActivationComponent& s) {
        s.addToDesktop(0); // a window handle: JUCE gives accessibility handlers only on one
        juce::Label* code = nullptr;
        for (auto* child : s.getChildren()) {
            if (auto* l = dynamic_cast<juce::Label*>(child);
                l != nullptr && l->isVisible() && l->getText() == "KQ7-4MX") {
                code = l;
            }
        }
        REQUIRE(code != nullptr);
        auto* handler = code->getAccessibilityHandler();
        REQUIRE(handler != nullptr);
        CHECK(handler->getTitle() == "K Q 7 - 4 M X");
        // Other words read as they show.
        for (auto* child : s.getChildren()) {
            if (auto* l = dynamic_cast<juce::Label*>(child);
                l != nullptr && l != code && l->getText().isNotEmpty()) {
                auto* h = l->getAccessibilityHandler();
                REQUIRE(h != nullptr);
                CHECK(h->getTitle() == l->getText());
            }
        }
        s.removeFromDesktop();
    });
}
