// What the window says when the licence server refuses the build itself (its publishable key
// was revoked) or can't answer: the customer is told what to do, never "Something went
// wrong", and a licence in hand says so while it still works.
#include "juce_harness.hpp"
#include "screen_probe.hpp"

#include <catch2/catch_test_macros.hpp>
#include <tuple>

using afterglow::LicenseState;
using afterglow::Outcome;
using afterglow::juce_adapter::ActivationComponent;
using afterglow::juce_adapter::detailsLine;
using afterglow::juce_adapter::diagnosticsReport;
using afterglow::juce_adapter::LicenseController;
using afterglow::juce_adapter::outcomeMessage;
using namespace afterglow::test;

namespace {
const char* const kRefused = "The licence server doesn't accept this copy of the plugin "
                             "(INVALID_API_KEY). Install the latest version, or contact the "
                             "seller.";

/// A controller on the fake API with its window, licensed with SERIAL-1 when asked.
struct Window {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    LicenseController controller{
        [this] { return std::make_unique<FakeBackend>(api, machine, api); }};
    ActivationComponent screens{controller};

    explicit Window(bool licensed, int height = 500) {
        api.addLicense("SERIAL-1");
        screens.setSize(520, height);
        controller.start();
        REQUIRE(waitFor([&] { return state() == LicenseState::Unlicensed; }));
        if (licensed) {
            controller.activate("SERIAL-1");
            REQUIRE(waitFor([&] { return state() == LicenseState::Licensed; }));
        }
    }
    LicenseState state() { return controller.view().snapshot.state; }
    void pass(std::int64_t seconds) {
        server.advance(seconds);
        machine.advance(seconds);
    }
    void check() {
        const auto before = controller.view().lastAtUnix;
        pass(1);
        controller.checkNow();
        REQUIRE(waitFor([&] {
            const auto v = controller.view();
            return !v.busy && v.lastAction == afterglow::juce_adapter::Action::Check &&
                   v.lastAtUnix != before;
        }));
    }
};
} // namespace

TEST_CASE("words: a refused key and a server in trouble have sentences of their own", "[words]") {
    Outcome o;
    o.kind = Outcome::Kind::Unreachable;
    o.code = "INVALID_API_KEY";
    CHECK(outcomeMessage(o) == kRefused);
    for (const char* code : {"API_KEY_KIND_NOT_ALLOWED", "MISSING_CREDENTIALS"}) {
        o.code = code;
        CHECK(outcomeMessage(o).startsWith("The licence server doesn't accept this copy"));
        CHECK(outcomeMessage(o).contains(code)); // the seller's support can tell which
    }
    for (const char* code : {"UNAVAILABLE", "INTERNAL"}) {
        o.code = code;
        CHECK(outcomeMessage(o) ==
              "The licence server can't answer right now. Try again in a few minutes.");
    }
}

// The server says the build is too old, or answers with what this build can't verify: updating is
// what helps, and never the connection or the clock.
TEST_CASE("words: too old a build and an unverified answer say to update", "[words]") {
    for (const auto& [code, activation, details] :
         {std::tuple{"CLIENT_UPGRADE_REQUIRED", "This version of the plugin is too old",
                     "Your licence can't be checked: this version of the plugin is too old."},
          {"ANSWER_NOT_TRUSTED", "The licence server's answer couldn't be verified",
           "Your licence can't be checked: the licence server's answer couldn't be verified."}}) {
        INFO(code);
        for (const auto kind : {Outcome::Kind::Unreachable, Outcome::Kind::Failed}) {
            Outcome o;
            o.kind = kind;
            o.code = code;
            CHECK(outcomeMessage(o).startsWith(activation));
            CHECK(outcomeMessage(o).containsIgnoreCase("install the latest version"));
            CHECK_FALSE(outcomeMessage(o).containsIgnoreCase("connection"));
        }
        afterglow::juce_adapter::View v;
        v.snapshot.state = LicenseState::GracePeriod;
        v.serviceProblem = code;
        CHECK(detailsLine(v, v.nowUnix).contains(details));
    }
}

TEST_CASE("screens: a build too old for the server says so, with the licence it has",
          "[screens][service]") {
    Window w(true, 640);
    w.api.inTheWay = afterglow::HttpResponse{
        426, R"({"error":{"type":"invalid_request","code":"CLIENT_UPGRADE_REQUIRED"}})"};
    w.check();
    CHECK(w.state() == LicenseState::Licensed);
    CHECK(waitFor([&] {
        return shows(w.screens, "Your licence can't be checked: this version of the plugin is "
                                "too old. Install the latest version.");
    }));
    w.pass(3 * 86'400);
    w.check();
    REQUIRE(waitFor([&] { return w.state() == LicenseState::GracePeriod; }));
    CHECK(waitFor([&] {
        return shows(w.screens, "This plugin can't check your licence: this version is too old");
    }));
    CHECK_FALSE(shows(w.screens, "Connect this computer"));
    fitsAndSnapshot(w.screens, "too-old-grace");
    w.pass(kGrace);
    w.check();
    REQUIRE(waitFor([&] { return w.state() == LicenseState::Expired; }));
    CHECK(waitFor([&] {
        return shows(w.screens, "This plugin couldn't check your licence: this version is too old");
    }));
    fitsAndSnapshot(w.screens, "too-old-expired");
}

TEST_CASE("screens: a revoked key on activation says to update, not that something went wrong",
          "[screens][service]") {
    Window w(false);
    w.api.keyRevoked = true;
    w.controller.activate("SERIAL-1");
    REQUIRE(waitFor([&] {
        const auto v = w.controller.view();
        return !v.busy && v.last.kind == Outcome::Kind::Unreachable;
    }));
    CHECK(w.controller.view().last.code == "INVALID_API_KEY");
    CHECK(waitFor([&] { return shows(w.screens, kRefused); }));
    CHECK_FALSE(shows(w.screens, "Something went wrong"));
    CHECK_FALSE(shows(w.screens, "Couldn't reach"));
    CHECK(w.state() == LicenseState::Unlicensed);
    fitsAndSnapshot(w.screens, "key-refused-activation");
}

TEST_CASE("screens: a licence whose build is refused goes on, and says so once",
          "[screens][service]") {
    Window w(true, 640); // room for the notice: in a small window it gives way to the details
    w.api.keyRevoked = true;
    w.check();
    auto v = w.controller.view();
    CHECK(v.snapshot.state == LicenseState::Licensed); // no verdict on the licence
    CHECK(v.serviceProblem == "INVALID_API_KEY");
    CHECK(v.notices == 1);
    const juce::String told = "Your licence can't be checked: the licence server doesn't accept "
                              "this copy of the plugin (INVALID_API_KEY). Install the latest "
                              "version, or contact the seller.";
    CHECK(waitFor([&] { return shows(w.screens, told); })); // the notice
    CHECK(detailsLine(v, v.nowUnix).contains(told));
    CHECK(diagnosticsReport(v, v.nowUnix).contains("Server refuses this build: INVALID_API_KEY"));
    fitsAndSnapshot(w.screens, "key-refused-licensed");

    w.check(); // still refused: nothing new to tell
    CHECK(w.controller.view().notices == 1);

    // Past a day unchecked, the callout says why, and that no connection will help.
    w.pass(3 * 86'400);
    w.check();
    REQUIRE(waitFor([&] { return w.state() == LicenseState::GracePeriod; }));
    CHECK(waitFor([&] { return shows(w.screens, "This plugin can't check your licence: the"); }));
    CHECK_FALSE(shows(w.screens, "Connect this computer"));
    fitsAndSnapshot(w.screens, "key-refused-grace");

    // The token ends unchecked: the plugin stops, and says it is the build, not the licence.
    w.pass(kGrace);
    w.check();
    REQUIRE(waitFor([&] { return w.state() == LicenseState::Expired; }));
    CHECK(waitFor(
        [&] { return shows(w.screens, "This plugin couldn't check your licence: the licence"); }));
    fitsAndSnapshot(w.screens, "key-refused-expired");

    w.api.keyRevoked = false; // a build with a working key
    w.check();
    REQUIRE(waitFor([&] { return w.state() == LicenseState::Licensed; }));
    v = w.controller.view();
    CHECK(v.serviceProblem.empty());
    CHECK_FALSE(detailsLine(v, v.nowUnix).contains("can't be checked"));
}

TEST_CASE("screens: a mistyped trial email says so, and asks the server nothing",
          "[screens][trial]") {
    Window w(false);
    pickTab(w.screens, "Free trial");
    juce::TextEditor* email = nullptr;
    for (auto* child : w.screens.getChildren()) {
        if (auto* e = dynamic_cast<juce::TextEditor*>(child); e != nullptr && e->isVisible()) {
            email = e;
        }
    }
    REQUIRE(email != nullptr);
    email->setText("mira@example", true);
    button(w.screens, "Start trial").onClick();
    REQUIRE(waitFor([&] {
        const auto v = w.controller.view();
        return !v.busy && v.last.code == "EMAIL_INVALID";
    }));
    CHECK(waitFor([&] {
        return shows(w.screens,
                     "That email address doesn't look right. Correct it, or leave it empty.");
    }));
    CHECK_FALSE(shows(w.screens, "Something went wrong"));
    CHECK(w.api.calls("/trials") == 0);
    CHECK(w.state() == LicenseState::Unlicensed);
    fitsAndSnapshot(w.screens, "trial-email-refused");

    email->setText("mira@example.com", true);
    button(w.screens, "Start trial").onClick();
    REQUIRE(waitFor([&] { return w.state() == LicenseState::Trial; }));
}
