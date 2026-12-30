// The activation screens: each state draws, with the actions it should offer. With
// AFTERGLOW_SNAPSHOT_DIR set, each is also written there as a PNG for a person to look at.
#include "juce_harness.hpp"
#include "screen_probe.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <set>
#include <stdexcept>
#include <vector>

using afterglow::LicenseState;
using afterglow::juce_adapter::ActivationComponent;
using afterglow::juce_adapter::LicenseController;
using afterglow::juce_adapter::resultMessage;
using namespace afterglow::test;

TEST_CASE("screens: not activated, then licensed", "[screens]") {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    api.addLicense("SERIAL-1");
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, machine, api); });
    ActivationComponent screens(controller);
    screens.setSize(520, 500);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    // The Activate tab: Activate and Sign in; the trial and the files have tabs of their own.
    CHECK(waitFor([&] { return visibleButtons(screens) == 2; }));
    CHECK(tabNames(screens) == juce::StringArray{"Activate", "Free trial", "Offline"});
    // The serial field shows the format Afterglow's serials have (vectors/serials.tsv).
    bool agwHint = false;
    for (auto* child : screens.getChildren()) {
        if (auto* e = dynamic_cast<juce::TextEditor*>(child)) {
            agwHint = agwHint ||
                      e->getTextToShowWhenEmpty() == "Serial, e.g. AGW-XXXXX-XXXXX-XXXXX-XXXXX";
        }
    }
    CHECK(agwHint);
    fitsAndSnapshot(screens, "unlicensed");

    controller.activate("NOPE");
    REQUIRE(waitFor([&] { return !controller.view().busy; }));
    fitsAndSnapshot(screens, "wrong-serial");

    controller.activate("SERIAL-1");
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Licensed; }));
    CHECK(waitFor([&] { return visibleButtons(screens) == 2; })); // check now, deactivate
    fitsAndSnapshot(screens, "licensed");
}

TEST_CASE("screens: signing in with an account shows the code, then the licence", "[screens]") {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    api.addLicense("SERIAL-1");
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, machine, api); });
    ActivationComponent screens(controller);
    screens.setSize(520, 500);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    controller.signInWithAccount(); // not the button: the test opens no browser
    REQUIRE(waitFor([&] { return controller.view().signIn.has_value(); }));
    const std::string code = controller.view().signIn->userCode;
    // Open the page again, copy link, cancel.
    CHECK(waitFor([&] { return visibleButtons(screens) == 3; }));
    fitsAndSnapshot(screens, "signing-in");

    api.approveGrant(code, "SERIAL-1");
    server.advance(5);
    machine.advance(5);
    controller.checkNow(); // wakes the worker, which polls
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Licensed; }));
    CHECK_FALSE(controller.view().signIn.has_value());
    CHECK(waitFor([&] { return visibleButtons(screens) == 2; }));
}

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
    a.setSize(520, 500);
    b.setSize(520, 500);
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

// "Open the browser and close this": the opener runs when no refresh is under way.
TEST_CASE("screens: the page's opener may close the window", "[screens]") {
    FakeClock server{1'795'780'800};
    FakeApi api{server};
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, server, api); });
    int opened = 0;
    std::unique_ptr<ActivationComponent> screens;
    const auto show = [&] {
        screens = std::make_unique<ActivationComponent>(controller);
        screens->setPageOpener([&](const juce::String&) {
            screens.reset();
            ++opened; // what it captured is still there
        });
        screens->setSize(520, 500);
    };
    show();
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    button(*screens, "Sign in with your account").onClick();
    REQUIRE(waitFor([&] { return opened == 1; }));
    CHECK(screens == nullptr);
}

// A floating licence: its seat renews on its own (no Check now); giving it back says so and
// keeps the computer set up; removing the licence takes two clicks.
TEST_CASE("screens: a floating seat, given back, taken again, then removed", "[screens]") {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    api.addLicense("SERIAL-F").floating = true;
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, machine, api); });
    ActivationComponent screens(controller);
    screens.setSize(520, 500);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    controller.activate("SERIAL-F");
    REQUIRE(
        waitFor([&] { return controller.view().snapshot.state == LicenseState::FloatingLeased; }));
    waitFor([] { return false; }, 50);
    CHECK(visibleButtonTexts(screens) == std::set<juce::String>{"Give seat back",
                                                                "Borrow for 7 days",
                                                                "Remove from this computer"});
    fitsAndSnapshot(screens, "floating");

    button(screens, "Give seat back").onClick();
    REQUIRE(waitFor([&] { return controller.view().seatGivenBack && !controller.view().busy; }));
    waitFor([] { return false; }, 50);
    CHECK(controller.view().snapshot.state == LicenseState::FloatingLeaseLost);
    // A seat to take again, or another serial: a new session can't play without a seat.
    CHECK(visibleButtonTexts(screens) == std::set<juce::String>{"Take a seat",
                                                                "Remove from this computer",
                                                                "Use a different serial"});
    fitsAndSnapshot(screens, "floating-given-back");

    button(screens, "Take a seat").onClick();
    REQUIRE(
        waitFor([&] { return controller.view().snapshot.state == LicenseState::FloatingLeased; }));

    button(screens, "Remove from this computer").onClick(); // asks first
    waitFor([] { return false; }, 100);
    CHECK(controller.view().snapshot.state == LicenseState::FloatingLeased);
    button(screens, "Remove").onClick(); // the sheet's: Cancel has the focus, Remove removes
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
}

namespace {
/// Borrows a seat on machines whose clocks start at start, gives it back early, and lets the
/// borrow end: Remove shows only from its end, which the screen learns with no command.
void borrowUntilItsEnd(std::int64_t start) {
    INFO("clocks start at " << start);
    FakeClock server{start};
    FakeClock machine{start};
    FakeApi api{server};
    api.addLicense("SERIAL-F").floating = true;
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, machine, api); });
    ActivationComponent screens(controller);
    screens.setSize(520, 500);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    controller.activate("SERIAL-F");
    REQUIRE(
        waitFor([&] { return controller.view().snapshot.state == LicenseState::FloatingLeased; }));
    // A seat for minutes, not a borrow: measured from the clock it was leased by.
    CHECK(waitFor([&] { return shows(screens, "Your seat renews while the plugin is open"); }));
    button(screens, "Borrow for 7 days").onClick();
    REQUIRE(
        waitFor([&] { return controller.view().borrowHeldUntil > 0 && !controller.view().busy; }));
    waitFor([] { return false; }, 50);
    CHECK(visibleButtonTexts(screens) ==
          std::set<juce::String>{"Give seat back", "Borrow for 7 days"});
    CHECK(shows(screens, "Borrowed until "));

    button(screens, "Give seat back").onClick();
    REQUIRE(waitFor([&] { return controller.view().seatGivenBack && !controller.view().busy; }));
    waitFor([] { return false; }, 50);
    CHECK(controller.view().last.seatFreesAtUnix == controller.view().borrowHeldUntil);
    CHECK(resultMessage(controller.view()).startsWith("Given back early: others can use the seat"));
    CHECK(visibleButtonTexts(screens) ==
          std::set<juce::String>{"Take a seat", "Use a different serial"});

    // A second before the end, as a command (one that changes nothing) dates the View...
    const std::int64_t end = controller.view().borrowHeldUntil;
    server.set(end - 1);
    machine.set(end - 1);
    controller.setBetaUpdates(false);
    REQUIRE(
        waitFor([&] { return controller.view().nowUnix == end - 1 && !controller.view().busy; }));
    waitFor([] { return false; }, 50);
    CHECK(visibleButtonTexts(screens) ==
          std::set<juce::String>{"Take a seat", "Use a different serial"});
    // ...and at the end, with no command: the worker wakes for it and publishes.
    server.advance(1);
    machine.advance(1);
    CHECK(waitFor([&] {
        return visibleButtonTexts(screens) == std::set<juce::String>{"Take a seat",
                                                                     "Remove from this computer",
                                                                     "Use a different serial"};
    }));
    CHECK(controller.view().nowUnix >= end);
}
} // namespace

// A borrow counts on the server until its end, given back early or not, and the server refuses
// to deactivate the computer until then: Remove is hidden, and giving the seat back says when
// others can have it. The screen dates this by the controller's clock, never the wall clock:
// started long before and long after today, a screen that read the wall clock fails one run.
TEST_CASE("screens: a borrowed seat can't be removed until its end", "[screens]") {
    borrowUntilItsEnd(946'684'800);   // 2000-01-01
    borrowUntilItsEnd(4'102'444'800); // 2100-01-01
}

// No answer says whether the policy allows borrowing before a borrow is asked for, so the
// button shows; the server's refusal says why, and the button goes for this licence.
TEST_CASE("screens: a policy without borrowing says so, and the button goes", "[screens]") {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    auto& licence = api.addLicense("SERIAL-F", true);
    licence.borrowing = false;
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, machine, api); });
    ActivationComponent screens(controller);
    screens.setSize(520, 500);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    controller.activate("SERIAL-F");
    REQUIRE(
        waitFor([&] { return controller.view().snapshot.state == LicenseState::FloatingLeased; }));
    button(screens, "Borrow for 7 days").onClick();
    REQUIRE(waitFor([&] {
        return controller.view().lastAction == afterglow::juce_adapter::Action::Borrow &&
               !controller.view().busy;
    }));
    CHECK(resultMessage(controller.view()) ==
          "This licence doesn't allow borrowing a seat to use offline.");
    CHECK(waitFor([&] {
        return visibleButtonTexts(screens) ==
               std::set<juce::String>{"Give seat back", "Remove from this computer"};
    }));
    CHECK(controller.view().snapshot.state == LicenseState::FloatingLeased); // seat kept

    // Another licence, whose policy lends seats, offers Borrow again.
    api.addLicense("SERIAL-G", true);
    controller.deactivate();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    controller.activate("SERIAL-G");
    REQUIRE(
        waitFor([&] { return controller.view().snapshot.state == LicenseState::FloatingLeased; }));
    CHECK(waitFor([&] { return visibleButtonTexts(screens).count("Borrow for 7 days") == 1; }));
}

// Check now's answer stays on screen, with the time it was checked.
TEST_CASE("screens: Check now says when it checked", "[screens]") {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    api.addLicense("SERIAL-1");
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, machine, api); });
    ActivationComponent screens(controller);
    screens.setSize(520, 500);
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
    CHECK(shows(screens, "Checked with the licence server at "));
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
    screens.setSize(520, 500);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    controller.activate("SERIAL-1");
    REQUIRE(waitFor([&] { return controller.view().update.has_value(); }));
    waitFor([] { return false; }, 50);
    CHECK(visibleButtonTexts(screens).count("Download 1.4.0") == 1);
    fitsAndSnapshot(screens, "update-available");
    button(screens, "Download 1.4.0").onClick();
    CHECK(opened == std::vector<juce::String>{"https://portal.example.com/downloads?license=x"});
}

// The server answers NOT_FOUND to a trial on a product without one: not a serial's NOT_FOUND.
TEST_CASE("screens: a trial on a product without one says so", "[screens]") {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    api.trialOffered = false;
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, machine, api); });
    ActivationComponent screens(controller);
    screens.setSize(520, 500);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    controller.startTrial("me@example.com");
    REQUIRE(waitFor([&] {
        return controller.view().lastAction == afterglow::juce_adapter::Action::Trial &&
               !controller.view().busy;
    }));
    CHECK(controller.view().last.code == "NOT_FOUND");
    CHECK(resultMessage(controller.view()) == "No trial is available for this plugin.");
    // The button goes for the rest of the session: asking again would only say so again.
    CHECK_FALSE(controller.view().trialOffered);
    CHECK(waitFor([&] { return visibleButtonTexts(screens).count("Start trial") == 0; }));
    CHECK(visibleButtonTexts(screens).count("Activate") == 1);
    controller.activate("NOPE"); // a serial's NOT_FOUND keeps its own words
    REQUIRE(waitFor([&] {
        return controller.view().lastAction == afterglow::juce_adapter::Action::Activate &&
               !controller.view().busy;
    }));
    CHECK(resultMessage(controller.view()).startsWith("That serial wasn't found."));
}

// A build for a product sold without a trial says so (PluginConfig::offersTrial): no button.
TEST_CASE("screens: a product without a trial offers none", "[screens]") {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    LicenseController controller([&] {
        auto b = std::make_unique<FakeBackend>(api, machine, api);
        b->trial = false;
        return b;
    });
    ActivationComponent screens(controller);
    screens.setSize(520, 500);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    CHECK(waitFor([&] { return visibleButtons(screens) == 2; })); // activate, sign in
    CHECK(tabNames(screens) == juce::StringArray{"Activate", "Offline"});
    pickTab(screens, "Offline");
    CHECK(visibleButtonTexts(screens) ==
          std::set<juce::String>{"Save request file...", "Load licence file..."});
    CHECK(visibleButtonTexts(screens).count("Start trial") == 0);
    fitsAndSnapshot(screens, "no-trial");
}

// An expired licence offers Check now: a renewal works at the server's next answer, without
// waiting for the hourly check.
TEST_CASE("screens: an expired licence checks again, and a renewal lifts it", "[screens]") {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    auto& lic = api.addLicense("SERIAL-1");
    lic.expiresAt = server.nowUnixSeconds() + 3600;
    lic.subscription = true;
    lic.paidThrough = lic.expiresAt;
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, machine, api); });
    ActivationComponent screens(controller);
    screens.setSize(520, 500);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    controller.activate("SERIAL-1");
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Licensed; }));
    server.advance(2 * 3600);
    machine.advance(2 * 3600);
    controller.checkNow();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Expired; }));
    CHECK(waitFor([&] { return visibleButtonTexts(screens).count("Check now") == 1; }));
    // The words follow the buttons a refresh later: wait for them, as for the buttons.
    CHECK(waitFor([&] { return shows(screens, "Your subscription has lapsed"); }));
    fitsAndSnapshot(screens, "expired-check-now");
    server.advance(60);
    machine.advance(60);
    button(screens, "Check now").onClick(); // not renewed yet
    REQUIRE(waitFor([&] {
        return controller.view().lastAction == afterglow::juce_adapter::Action::Check &&
               !controller.view().busy && controller.view().lastAtUnix == machine.nowUnixSeconds();
    }));
    CHECK(resultMessage(controller.view()).contains("it has still expired"));
    lic.expiresAt += 30 * 86'400; // renewed in the portal
    lic.paidThrough = lic.expiresAt;
    button(screens, "Check now").onClick();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Licensed; }));
    CHECK(waitFor([&] { return shows(screens, "Subscription paid until "); }));
}

// An ended trial has nothing to renew: no Check now, and the headline says the trial ended.
TEST_CASE("screens: an ended trial offers no Check now", "[screens]") {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    api.trialSeconds = 3600;
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, machine, api); });
    ActivationComponent screens(controller);
    screens.setSize(520, 500);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    controller.startTrial("me@example.com");
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Trial; }));
    server.advance(2 * 3600);
    machine.advance(2 * 3600);
    controller.checkNow();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Expired; }));
    REQUIRE(waitFor([&] { return shows(screens, "Your trial has ended"); }));
    CHECK(visibleButtonTexts(screens).count("Check now") == 0);
    // Nor another trial: the server would refuse it (TRIAL_USED).
    CHECK(visibleButtonTexts(screens).count("Start trial") == 0);
}

// A "Licence..." menu item's window: hidden until opened, hidden again by its close button
// (not destroyed, so it opens where it was left), and the same screens inside.
TEST_CASE("screens: the activation window opens, hides and opens again", "[screens]") {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, machine, api); });
    afterglow::juce_adapter::ActivationWindow window(controller, "Demo licence");
    CHECK_FALSE(window.isVisible());
    CHECK(window.getName() == "Demo licence");
    window.open();
    CHECK(window.isVisible());
    CHECK(window.getContentComponent() == &window.screens());
    CHECK(window.screens().getWidth() == afterglow::juce_adapter::ActivationWindow::kWidth);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    CHECK(visibleButtonTexts(window.screens()).count("Activate") == 1);
    // Moved by the customer (the system may adjust the spot): reopened there, not centred.
    window.setTopLeftPosition(window.getX() + 40, window.getY() + 30);
    const auto left = window.getPosition();
    window.closeButtonPressed();
    CHECK_FALSE(window.isVisible());
    window.open();
    CHECK(window.isVisible());
    CHECK(window.getPosition() == left);
}
