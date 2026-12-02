// The activation screens: each state draws, with the actions it should offer. With
// AFTERGLOW_SNAPSHOT_DIR set, each is also written there as a PNG for a person to look at.
#include "juce_harness.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <set>
#include <stdexcept>
#include <vector>

using afterglow::LicenseState;
using afterglow::juce_adapter::ActivationComponent;
using afterglow::juce_adapter::LicenseController;
using namespace afterglow::test;

namespace {

void snapshot(juce::Component& c, const char* name) {
    const char* dir = std::getenv("AFTERGLOW_SNAPSHOT_DIR");
    if (dir == nullptr) {
        return;
    }
    const auto image = c.createComponentSnapshot(c.getLocalBounds(), true, 2.0F);
    juce::FileOutputStream out(juce::File(dir).getChildFile(juce::String(name) + ".png"));
    out.setPosition(0);
    out.truncate();
    juce::PNGImageFormat().writeImageToStream(image, out);
}

int visibleButtons(juce::Component& c) {
    int n = 0;
    for (auto* child : c.getChildren()) {
        n += dynamic_cast<juce::TextButton*>(child) != nullptr && child->isVisible() ? 1 : 0;
    }
    return n;
}

} // namespace

TEST_CASE("screens: not activated, then licensed", "[screens]") {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    api.addLicense("SERIAL-1");
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, machine, api); });
    ActivationComponent screens(controller);
    screens.setSize(480, 360);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    CHECK(visibleButtons(screens) == 5); // activate, trial, sign in, save request, load file
    snapshot(screens, "unlicensed");

    controller.activate("NOPE");
    REQUIRE(waitFor([&] { return !controller.view().busy; }));
    snapshot(screens, "wrong-serial");

    controller.activate("SERIAL-1");
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Licensed; }));
    CHECK(visibleButtons(screens) == 2); // check now, deactivate
    snapshot(screens, "licensed");
}

TEST_CASE("screens: signing in with an account shows the code, then the licence", "[screens]") {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    api.addLicense("SERIAL-1");
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, machine, api); });
    ActivationComponent screens(controller);
    screens.setSize(480, 360);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    controller.signInWithAccount(); // not the button: the test opens no browser
    REQUIRE(waitFor([&] { return controller.view().signIn.has_value(); }));
    const std::string code = controller.view().signIn->userCode;
    CHECK(visibleButtons(screens) == 3); // open the page again, copy link, cancel
    snapshot(screens, "signing-in");

    api.approveGrant(code, "SERIAL-1");
    server.advance(5);
    machine.advance(5);
    controller.checkNow(); // wakes the worker, which polls
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Licensed; }));
    CHECK_FALSE(controller.view().signIn.has_value());
    CHECK(visibleButtons(screens) == 2);
}

namespace {
/// The window's button with text, to click as a person would.
juce::Button& button(juce::Component& c, const juce::String& text) {
    for (auto* child : c.getChildren()) {
        if (auto* b = dynamic_cast<juce::TextButton*>(child);
            b != nullptr && b->getButtonText() == text) {
            return *b;
        }
    }
    FAIL("no button " << text);
    throw std::logic_error("unreachable");
}
} // namespace

// Two windows on one plugin (two editors open): only the window that asked opens the page,
// once per code; once that sign-in is over, the other window's next code is not its to open.
TEST_CASE("screens: the page opens once, only from the window that asked", "[screens]") {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, machine, api); });
    ActivationComponent a(controller), b(controller);
    std::vector<juce::String> openedA, openedB;
    a.setPageOpener([&](const juce::String& u) { openedA.push_back(u); });
    b.setPageOpener([&](const juce::String& u) { openedB.push_back(u); });
    a.setSize(480, 360);
    b.setSize(480, 360);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));

    button(a, "Sign in with your account").onClick();
    button(a, "Sign in with your account").onClick(); // before the answer: still one code
    REQUIRE(waitFor([&] { return !openedA.empty(); }));
    const std::string first = controller.view().signIn->userCode;
    controller.checkNow(); // more refreshes: the page is not opened again
    waitFor([] { return false; }, 100);
    CHECK(openedA == std::vector<juce::String>{
                         juce::String(controller.view().signIn->verificationUriComplete)});
    CHECK(openedB.empty());
    CHECK(api.calls("/device_grants") == 1);

    api.denyGrant(first); // over: denied in the browser
    server.advance(5);
    machine.advance(5);
    controller.checkNow();
    REQUIRE(waitFor([&] { return !controller.view().signIn && !controller.view().busy; }));

    button(b, "Sign in with your account").onClick();
    REQUIRE(waitFor([&] { return !openedB.empty(); }));
    waitFor([] { return false; }, 100);
    CHECK(openedA.size() == 1); // window a asked once, and that sign-in is over
    CHECK(openedB.size() == 1);

    button(b, "Open the page again").onClick();
    CHECK(openedB.size() == 2);
}

namespace {
/// The texts of the visible buttons, in no order.
std::set<juce::String> visibleButtonTexts(juce::Component& c) {
    std::set<juce::String> out;
    for (auto* child : c.getChildren()) {
        if (auto* b = dynamic_cast<juce::TextButton*>(child); b != nullptr && b->isVisible()) {
            out.insert(b->getButtonText());
        }
    }
    return out;
}
} // namespace

// A floating licence: its seat renews on its own (no Check now); giving it back says so and
// keeps the computer set up; removing the licence takes two clicks.
TEST_CASE("screens: a floating seat, given back, taken again, then removed", "[screens]") {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    api.addLicense("SERIAL-F").floating = true;
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, machine, api); });
    ActivationComponent screens(controller);
    screens.setSize(620, 360);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    controller.activate("SERIAL-F");
    REQUIRE(
        waitFor([&] { return controller.view().snapshot.state == LicenseState::FloatingLeased; }));
    waitFor([] { return false; }, 50);
    CHECK(visibleButtonTexts(screens) == std::set<juce::String>{"Give seat back",
                                                                "Borrow for 7 days",
                                                                "Remove from this computer"});
    snapshot(screens, "floating");

    button(screens, "Give seat back").onClick();
    REQUIRE(waitFor([&] { return controller.view().seatGivenBack && !controller.view().busy; }));
    waitFor([] { return false; }, 50);
    CHECK(controller.view().snapshot.state == LicenseState::FloatingLeaseLost);
    CHECK(visibleButtonTexts(screens) ==
          std::set<juce::String>{"Take a seat", "Remove from this computer"});
    snapshot(screens, "floating-given-back");

    button(screens, "Take a seat").onClick();
    REQUIRE(
        waitFor([&] { return controller.view().snapshot.state == LicenseState::FloatingLeased; }));

    button(screens, "Remove from this computer").onClick(); // asks first
    waitFor([] { return false; }, 100);
    CHECK(controller.view().snapshot.state == LicenseState::FloatingLeased);
    button(screens, "Click again to remove").onClick();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
}

// Check now's answer stays on screen, with the time it was checked.
TEST_CASE("screens: Check now says when it checked", "[screens]") {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    api.addLicense("SERIAL-1");
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, machine, api); });
    ActivationComponent screens(controller);
    screens.setSize(620, 360);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    controller.activate("SERIAL-1");
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Licensed; }));
    button(screens, "Check now").onClick();
    REQUIRE(waitFor([&] {
        return controller.view().lastAction == afterglow::juce_adapter::Action::Check &&
               !controller.view().busy;
    }));
    waitFor([] { return false; }, 300); // later refreshes keep it
    bool shown = false;
    for (auto* child : screens.getChildren()) {
        if (auto* l = dynamic_cast<juce::Label*>(child); l != nullptr && l->isVisible()) {
            shown = shown || l->getText().startsWith("Checked with the licence server at ");
        }
    }
    CHECK(shown);
}

// A licence in use checks for updates in the background; an offer shows with a button that
// opens the portal page it names.
TEST_CASE("screens: an update offered opens the portal page", "[screens]") {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    api.addLicense("SERIAL-1");
    api.updatesBody =
        R"({"code":"UPDATE_AVAILABLE","update":{"version":"1.4.0","notes":"Faster."},)"
        R"("newest":null,"download_url":"https://portal.example.com/downloads?license=x"})";
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, machine, api); });
    ActivationComponent screens(controller);
    std::vector<juce::String> opened;
    screens.setPageOpener([&](const juce::String& u) { opened.push_back(u); });
    screens.setSize(620, 360);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    controller.activate("SERIAL-1");
    REQUIRE(waitFor([&] { return controller.view().update.has_value(); }));
    waitFor([] { return false; }, 50);
    CHECK(visibleButtonTexts(screens).count("Download 1.4.0") == 1);
    snapshot(screens, "update-available");
    button(screens, "Download 1.4.0").onClick();
    CHECK(opened == std::vector<juce::String>{"https://portal.example.com/downloads?license=x"});
}
