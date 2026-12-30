// What the screens do as they come on screen and leave it.
#include "juce_harness.hpp"
#include "screen_probe.hpp"

#include <catch2/catch_test_macros.hpp>

using afterglow::LicenseState;
using afterglow::juce_adapter::ActivationComponent;
using afterglow::juce_adapter::LicenseController;
using namespace afterglow::test;

namespace {
constexpr std::int64_t kNow = 1'795'780'800;
} // namespace

// A host may open the editor before prepareToPlay(), or with no audio device never call it: the
// customer must still be able to activate. An editor only made, as a scan may, starts nothing.
TEST_CASE("screens: the first showing starts the controller, making them doesn't", "[screens]") {
    FakeClock clock{kNow};
    FakeApi api{clock};
    std::atomic<int> made{0};
    LicenseController controller([&] {
        ++made;
        return std::make_unique<FakeBackend>(api, clock, api);
    });
    juce::Component editor;
    ActivationComponent screens(controller);
    editor.addAndMakeVisible(screens);
    editor.setSize(520, 500);
    screens.setBounds(editor.getLocalBounds());
    CHECK_FALSE(waitFor([&] { return made > 0; }, 100));
    editor.addToDesktop(0);
    editor.setVisible(true);
    CHECK(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    CHECK(waitFor([&] { return button(screens, "Activate").isEnabled(); }));
    editor.setVisible(false);
    editor.setVisible(true);
    waitFor([] { return false; }, 50);
    CHECK(made == 1);
}

namespace {

/// The screens of a trial with "Activate with your serial" clicked, on a parent as an editor.
void withOtherSerial(const std::function<void(juce::Component&, ActivationComponent&)>& check) {
    LicenseController controller(
        [] { return std::unique_ptr<afterglow::juce_adapter::Backend>(); });
    ActivationComponent screens(controller);
    juce::Component editor;
    editor.addAndMakeVisible(screens);
    editor.setSize(520, 500);
    screens.setBounds(editor.getLocalBounds());
    afterglow::juce_adapter::View v;
    v.nowUnix = kNow;
    v.snapshot.state = LicenseState::Trial;
    v.licenseId = "lic_trial";
    v.claims.emplace();
    v.claims->valid = v.claims->trial = true;
    v.claims->exp = v.claims->trialUntil = kNow + 9 * 86'400;
    afterglow::juce_adapter::detail::showMadeUpView(controller, v);
    CHECK(findButton(screens, "Back") == nullptr);
    button(screens, "Activate with your serial").onClick();
    REQUIRE(visible<juce::TextEditor>(screens).size() == 1);
    check(editor, screens);
}

} // namespace

// Esc went back, but nothing on the screen said so: a trial user who clicked the link had lost
// the trial's screen, even after closing the window.
TEST_CASE("screens: another serial has a way back", "[screens]") {
    withOtherSerial([](juce::Component&, ActivationComponent& screens) {
        fitsAndSnapshot(screens, "other-serial-back");
        auto* back = findButton(screens, "Back");
        REQUIRE(back != nullptr);
        back->onClick();
        CHECK(findButton(screens, "Back") == nullptr);
        CHECK(findButton(screens, "Activate with your serial") != nullptr);
    });
}

TEST_CASE("screens: closed and opened again, they show the licence there is", "[screens]") {
    withOtherSerial([](juce::Component& editor, ActivationComponent& screens) {
        editor.addToDesktop(0);
        editor.setVisible(true);
        CHECK(findButton(screens, "Back") != nullptr); // coming on screen changes nothing
        editor.setVisible(false);
        editor.setVisible(true);
        CHECK(findButton(screens, "Back") == nullptr);
        CHECK(findButton(screens, "Activate with your serial") != nullptr);
    });
}
