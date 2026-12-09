// The confirm sheet over the licence window: it closes when the licence changes under it, it
// keeps dropped files, the keyboard and screen readers from the window behind it.
#include "juce_harness.hpp"
#include "screen_probe.hpp"

#include <catch2/catch_test_macros.hpp>
#include <functional>

using afterglow::LicenseState;
using afterglow::juce_adapter::ActivationComponent;
using afterglow::juce_adapter::Branding;
using afterglow::juce_adapter::forEachScreenState;
using afterglow::juce_adapter::LicenseController;
using afterglow::juce_adapter::ScreenPreviewOptions;
using namespace afterglow::test;

namespace {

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

/// What Tab visits in the window, in order, of what shows: each by its words or title.
juce::StringArray tabOrder(juce::Component& s) {
    juce::StringArray order;
    const auto traverser = s.createKeyboardFocusTraverser();
    REQUIRE(traverser != nullptr);
    for (auto* c : traverser->getAllComponents(&s)) {
        if (!c->isShowing() && !c->isVisible()) {
            continue;
        }
        auto* b = dynamic_cast<juce::Button*>(c);
        order.add(b != nullptr ? b->getButtonText() : c->getTitle());
    }
    return order;
}

/// Whether the sheet shows over the window.
bool sheetOpen(juce::Component& s) {
    return findButton(s, "Remove") != nullptr;
}

} // namespace

// Revoked (or removed from another window) while the sheet asks: the sheet goes, so its Remove
// can't act on a state the customer never saw it ask about.
TEST_CASE("sheet: a licence that changes under the sheet closes it", "[screens][sheet]") {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    auto& lic = api.addLicense("SERIAL-1");
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, machine, api); });
    ActivationComponent screens(controller);
    screens.setSize(520, 500);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    controller.activate("SERIAL-1");
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Licensed; }));
    REQUIRE(waitFor([&] { return findButton(screens, "Remove from this computer") != nullptr; }));
    button(screens, "Remove from this computer").onClick();
    REQUIRE(sheetOpen(screens));
    controller.checkNow(); // the same state: the sheet stays
    REQUIRE(waitFor([&] { return !controller.view().busy; }));
    waitFor([] { return false; }, 50);
    CHECK(sheetOpen(screens));

    lic.code = "REVOKED";
    controller.checkNow();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Revoked; }));
    CHECK(waitFor([&] { return !sheetOpen(screens); }));
}

TEST_CASE("sheet: a licence file dropped while the sheet asks is not taken", "[screens][sheet]") {
    inState("remove", [](ActivationComponent& s) {
        REQUIRE(sheetOpen(s));
        CHECK_FALSE(s.isInterestedInFileDrag({"/tmp/licence.agl"}));
    });
    inState("licensed",
            [](ActivationComponent& s) { CHECK(s.isInterestedInFileDrag({"/tmp/licence.agl"})); });
}

// Tab and a screen reader reach only the sheet's own parts while it asks, and the whole
// window again once it closes.
TEST_CASE("sheet: the window behind the sheet is out of reach", "[screens][sheet]") {
    inState("remove", [](ActivationComponent& s) {
        REQUIRE(sheetOpen(s));
        CHECK(tabOrder(s) == juce::StringArray{"Cancel", "Remove"});
        for (auto* child : s.getChildren()) {
            const bool sheet =
                dynamic_cast<afterglow::juce_adapter::detail::ConfirmSheet*>(child) != nullptr;
            INFO(child->getTitle() << " " << child->getName());
            CHECK(child->isAccessible() == sheet);
        }
        CHECK(s.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)));
        REQUIRE(waitFor([&] { return !sheetOpen(s); })); // the click is posted
        CHECK(tabOrder(s).contains("Remove from this computer"));
        for (auto* child : s.getChildren()) {
            CHECK(child->isAccessible());
        }
    });
}
