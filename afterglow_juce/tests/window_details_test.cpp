// The licence window's smaller promises: "Link copied" stays until the code changes, the
// window has a title for screen readers, an Activate that did nothing leaves no spinner
// waiting on its button, and a refused serial's red outline goes with the next action.
#include "juce_harness.hpp"
#include "screen_probe.hpp"

#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <functional>

using afterglow::LicenseState;
using afterglow::juce_adapter::ActivationComponent;
using afterglow::juce_adapter::Branding;
using afterglow::juce_adapter::buttonBusy;
using afterglow::juce_adapter::fieldError;
using afterglow::juce_adapter::forEachScreenState;
using afterglow::juce_adapter::LicenseController;
using afterglow::juce_adapter::ScreenPreviewOptions;
using namespace afterglow::test;

namespace {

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

juce::TextEditor* serialField(juce::Component& s) {
    for (auto* child : s.getChildren()) {
        if (auto* e = dynamic_cast<juce::TextEditor*>(child);
            e != nullptr && e->isVisible() && e->getTitle().startsWith("Serial")) {
            return e;
        }
    }
    return nullptr;
}

/// A controller on the fake API, unlicensed, with its window.
struct Unlicensed {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    LicenseController controller{
        [this] { return std::make_unique<FakeBackend>(api, machine, api); }};
    ActivationComponent screens{controller};

    Unlicensed() {
        screens.setSize(520, 500);
        controller.start();
        REQUIRE(
            waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    }
};

} // namespace

TEST_CASE("details: Link copied stays through the next refresh", "[screens][details]") {
    inState("sign-in", [](ActivationComponent& s) {
        juce::String copied;
        s.setClipboard([&copied](const juce::String& text) { copied = text; });
        button(s, "Copy link").onClick();
        CHECK(copied.isNotEmpty());
        CHECK(shows(s, "Link copied"));
        s.setText(nullptr); // a refresh, as any change of the controller's makes
        CHECK(shows(s, "Link copied"));
    });
}

TEST_CASE("details: the window has a title for screen readers", "[screens][details][a11y]") {
    Branding b;
    b.productName = "Meridian";
    ScreenPreviewOptions o;
    o.sizes = {{520, 500}};
    forEachScreenState(b, o, [&](const juce::String& state, ActivationComponent& s) {
        if (state == "unlicensed") {
            CHECK(s.getTitle() == "Meridian licence");
        }
    });
}

TEST_CASE("details: a window given no title is named in the screens' language", "[screens]") {
    using namespace afterglow::juce_adapter;
    LicenseController controller([] { return std::unique_ptr<Backend>(); });
    ActivationWindow window(controller);
    Branding b;
    b.productName = "Meridian";
    window.setBranding(b);
    window.screens().setText(ScreenText::in(ScreenLanguage::German));
    window.open();
    CHECK(window.getName() == "Meridian: Lizenz");
    CHECK(window.getTitle() == "Meridian: Lizenz"); // a screen reader's
    ActivationWindow named(controller, "My own title");
    named.open();
    CHECK(named.getName() == "My own title");
}

TEST_CASE("details: no full stop before the dot and the licence's ID", "[screens][details]") {
    using namespace afterglow::juce_adapter;
    for (const auto language :
         {ScreenLanguage::English, ScreenLanguage::German, ScreenLanguage::Japanese}) {
        ScreenPreviewOptions o;
        o.sizes = {{520, 500}};
        o.text = ScreenText::in(language);
        int captions = 0;
        forEachScreenState(Branding{}, o, [&](const juce::String& state, ActivationComponent& s) {
            if (state != "licensed") {
                return;
            }
            for (auto* label : visible<detail::ScreenLabel>(s)) {
                const juce::String words = label->getText();
                const int dot = words.indexOfChar(0xB7);
                if (dot > 1 && words.contains("lic_")) {
                    ++captions;
                    INFO(words);
                    CHECK(words[dot - 2] != '.');
                    CHECK(words[dot - 2] != 0x3002); // the Japanese full stop
                }
            }
        });
        CHECK(captions == 1);
    }
}

// The press set the button as the one at work; with an empty field Activate does nothing, so
// another action's work must not spin on it.
TEST_CASE("details: an Activate that did nothing leaves no spinner", "[screens][details]") {
    Unlicensed u;
    std::atomic<bool> hold{false};
    u.api.tamper = [&hold](std::string&) {
        for (int i = 0; i < 400 && hold.load(); ++i) {
            juce::Thread::sleep(5);
        }
    };
    auto& activate = button(u.screens, "Activate");
    activate.setState(juce::Button::buttonDown);
    activate.setState(juce::Button::buttonNormal);
    activate.onClick(); // the field is empty
    hold = true;
    u.controller.startTrial("");
    REQUIRE(waitFor([&] { return u.controller.view().busy; }));
    waitFor([] { return false; }, 100); // the window's refreshes
    CHECK_FALSE(buttonBusy(activate));
    hold = false;
    REQUIRE(waitFor([&] { return !u.controller.view().busy; }));
}

// A refused serial outlines the field in red; a trial started from the next tab is another
// action, and the outline is gone when the customer comes back.
TEST_CASE("details: a refused serial's outline goes with another action", "[screens][details]") {
    Unlicensed u;
    auto* field = serialField(u.screens);
    REQUIRE(field != nullptr);
    field->setText("AGW-WRONG-WRONG-WRONG-WRONG");
    waitFor([] { return false; }, 50); // the field tells the window of the change later
    button(u.screens, "Activate").onClick();
    REQUIRE(waitFor([&] { return fieldError(*field); }));
    // A typo is refused as SERIAL_MALFORMED, and reads as any serial that wasn't accepted.
    CHECK(u.controller.view().last.code == "SERIAL_MALFORMED");
    CHECK(shows(u.screens, "That serial wasn't accepted."));
    pickTab(u.screens, "Free trial");
    button(u.screens, "Start trial").onClick();
    REQUIRE(waitFor([&] {
        return u.controller.view().snapshot.state == LicenseState::Trial ||
               u.controller.view().lastAction == afterglow::juce_adapter::Action::Trial;
    }));
    REQUIRE(waitFor([&] { return !u.controller.view().busy; }));
    CHECK_FALSE(fieldError(*field));
}
