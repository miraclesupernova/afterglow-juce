// The screens' ways to a licence beyond a serial: Buy and Renew, the trial's own screen, and a
// licence file dropped on the screen.
#include "juce_harness.hpp"
#include "screen_probe.hpp"

#include <catch2/catch_test_macros.hpp>
#include <vector>

using afterglow::LicenseState;
using afterglow::juce_adapter::ActivationComponent;
using afterglow::juce_adapter::Branding;
using afterglow::juce_adapter::forEachScreenState;
using afterglow::juce_adapter::LicenseController;
using afterglow::juce_adapter::ScreenPreviewOptions;
using afterglow::juce_adapter::detail::kTickPitch;
using afterglow::juce_adapter::detail::ScreenLabel;
using namespace afterglow::test;

// A line of what the trial includes that wraps takes the rows it needs, and the ticks stay
// beside the first row of each line, not every 25 pixels.
TEST_CASE("screens: a trial line that wraps keeps its rows and its tick", "[screens]") {
    Branding b;
    b.trialIncludes = {"Every preset",
                       "Full quality export of every stem, bus and print, with no watermark "
                       "and no limit on length",
                       "Stems"};
    ScreenPreviewOptions o;
    o.sizes = {{440, 500}};
    bool seen = false;
    forEachScreenState(b, o, [&](const juce::String& state, ActivationComponent& s) {
        if (state != "trial-tab") {
            return;
        }
        seen = true;
        ScreenLabel* lines = nullptr;
        for (auto* c : s.getChildren()) {
            if (auto* l = dynamic_cast<ScreenLabel*>(c);
                l != nullptr && l->isVisible() && l->getText().startsWith("Every preset")) {
                lines = l;
            }
        }
        REQUIRE(lines != nullptr);
        const int rows = lines->heightFor(lines->getWidth()) / kTickPitch;
        REQUIRE(rows > 3); // the long line wraps at this width
        CHECK(lines->getHeight() >= (rows * kTickPitch) - 5);
        CHECK(misfits(s).empty());
        // The ticks, by their green: one beside row 0, row 1 and the last row, none beside
        // the long line's second row.
        const auto image = s.createComponentSnapshot(s.getLocalBounds(), true, 1.0F);
        const auto tickAt = [&](int row) {
            const auto r = lines->getBounds();
            for (int y = r.getY() + row * kTickPitch + 3; y < r.getY() + row * kTickPitch + 20;
                 ++y) {
                for (int x = r.getX() - 24; x < r.getX() - 8; ++x) {
                    const auto p = image.getPixelAt(x, y);
                    if (p.getGreen() > 150 && p.getRed() < 140) {
                        return true;
                    }
                }
            }
            return false;
        };
        CHECK(tickAt(0));
        CHECK(tickAt(1));
        CHECK_FALSE(tickAt(2));
        CHECK(tickAt(rows - 1));
    });
    REQUIRE(seen);
}

// The seller's buy link: https only, since the screens open it in the browser.
TEST_CASE("View::buyLink opens only an https link with a host") {
    afterglow::juce_adapter::View v;
    const auto link = [&v](const std::string& url) {
        v.buyUrl = url;
        return v.buyLink();
    };
    CHECK(link("https://shop.example.com/emberline") == "https://shop.example.com/emberline");
    CHECK(link("HTTPS://shop.example.com") == "HTTPS://shop.example.com");
    for (const char* refused :
         {"", "https://", "https:///path", "http://shop.example.com", "file:///Applications/x",
          "javascript:alert(1)", "shop.example.com", "https://shop.example.com/a b",
          "https://shop.example.com/\x01", "https://shop.example.com/caf\xc3\xa9",
          "httpsx//shop.example.com"}) {
        INFO(refused);
        CHECK(link(refused).empty());
    }
}

// With a buy link, Buy sits beside the ways to a licence, and Renew replaces it once a
// licence has lapsed; each opens the seller's page. No link, or a refused one: no button.
TEST_CASE("screens: Buy opens the seller's page, Renew once a licence lapsed", "[screens]") {
    constexpr auto kShop = "https://shop.example.com/emberline";
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    auto& lic = api.addLicense("SERIAL-1");
    lic.expiresAt = server.nowUnixSeconds() + 3600;
    LicenseController controller([&] {
        auto b = std::make_unique<FakeBackend>(api, machine, api);
        b->buy = kShop;
        return b;
    });
    ActivationComponent screens(controller);
    std::vector<juce::String> opened;
    screens.setPageOpener([&](const juce::String& u) { opened.push_back(u); });
    screens.setSize(520, 500);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    REQUIRE(waitFor([&] { return visibleButtonTexts(screens).count("Buy") == 1; }));
    fitsAndSnapshot(screens, "unlicensed-buy");
    button(screens, "Buy").onClick();
    CHECK(opened == std::vector<juce::String>{kShop});

    controller.activate("SERIAL-1"); // licensed: nothing to buy
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Licensed; }));
    CHECK(waitFor([&] { return visibleButtonTexts(screens).count("Buy") == 0; }));

    server.advance(2 * 3600);
    machine.advance(2 * 3600);
    controller.checkNow();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Expired; }));
    REQUIRE(waitFor([&] { return visibleButtonTexts(screens).count("Renew") == 1; }));
    CHECK(visibleButtonTexts(screens).count("Buy") == 0);
    CHECK(visibleButtonTexts(screens).count("Start trial") == 0); // renew, not a trial
    button(screens, "Renew").onClick();
    CHECK(opened.size() == 2);

    for (const char* refused : {"", "http://shop.example.com"}) {
        INFO("buy link '" << refused << "'");
        LicenseController plain([&] {
            auto b = std::make_unique<FakeBackend>(api, machine, api);
            b->buy = refused;
            return b;
        });
        ActivationComponent none(plain);
        none.setSize(520, 500);
        plain.start();
        REQUIRE(waitFor([&] { return plain.view().snapshot.state != LicenseState::Loading; }));
        waitFor([] { return false; }, 50);
        CHECK(visibleButtonTexts(none).count("Buy") == 0);
        CHECK(visibleButtonTexts(none).count("Renew") == 0);
    }
}

// A trial longer than the offline grace counts its days from the trial's end, not the
// token's; the screen says when it ends, what it includes, and offers Buy.
TEST_CASE("screens: a long trial counts its own days, with Buy", "[screens]") {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    api.trialSeconds = std::int64_t{30} * 86'400;
    LicenseController controller([&] {
        auto b = std::make_unique<FakeBackend>(api, machine, api);
        b->buy = "https://shop.example.com/emberline";
        return b;
    });
    ActivationComponent screens(controller);
    afterglow::juce_adapter::Branding branding;
    branding.trialIncludes = {"Every preset", "Full quality export"};
    screens.setBranding(branding);
    screens.setSize(520, 500);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    controller.startTrial("me@example.com");
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Trial; }));
    REQUIRE(controller.view().claims);
    CHECK(controller.view().claims->trialUntil > controller.view().claims->exp);
    CHECK(waitFor([&] { return shows(screens, "Trial: 30 days left"); }));
    CHECK(shows(screens, "Your trial ends on "));
    // What the trial includes is on the Free trial tab, before it starts; the running trial's
    // card has its end and its actions.
    CHECK_FALSE(shows(screens, "Every preset"));
    CHECK(visibleButtonTexts(screens).count("Buy") == 1);
    fitsAndSnapshot(screens, "trial");
}

// Signing in hides the trial and what it includes: the code's screen has its own rows, and
// the includes line left showing lay under its buttons.
TEST_CASE("screens: signing in hides what the trial includes", "[screens]") {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    api.trialSeconds = std::int64_t{30} * 86'400;
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, machine, api); });
    ActivationComponent screens(controller);
    afterglow::juce_adapter::Branding branding;
    branding.trialIncludes = {"Every preset", "Full quality export"};
    screens.setBranding(branding);
    screens.setSize(520, 500);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    pickTab(screens, "Free trial");
    CHECK(waitFor([&] { return shows(screens, "Every preset"); })); // the trial on offer
    controller.signInWithAccount(); // not the button: the test opens no browser
    REQUIRE(waitFor([&] { return controller.view().signIn.has_value(); }));
    CHECK(waitFor([&] { return visibleButtons(screens) == 3; }));
    CHECK_FALSE(shows(screens, "Every preset"));
    fitsAndSnapshot(screens, "signing-in-with-a-trial");
}

// A licence file dragged over the screen: it says it will take it, and stops saying so when
// the file leaves or lands.
TEST_CASE("screens: a licence file dragged over the screen shows it will be taken", "[screens]") {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, machine, api); });
    ActivationComponent screens(controller);
    screens.setSize(520, 500);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    const juce::StringArray file{"/Users/me/Desktop/emberline.agl"};
    CHECK(screens.isInterestedInFileDrag(file));
    CHECK_FALSE(screens.isInterestedInFileDrag(juce::StringArray{"/Users/me/notes.txt"}));
    screens.fileDragEnter(file, 10, 10);
    CHECK(shows(screens, "Drop to load the licence file"));
    // The overlay takes the body's place: no field or action left under it.
    CHECK(visibleButtons(screens) == 0);
    CHECK(tabNames(screens).isEmpty());
    fitsAndSnapshot(screens, "dropping");
    screens.fileDragExit(file);
    CHECK_FALSE(shows(screens, "Drop to load the licence file"));
    CHECK(visibleButtons(screens) == 2);

    // A dropped file that isn't a licence for this computer: the overlay goes, a refusal says
    // why, and the screen stays as it was.
    juce::TemporaryFile bad(".agl");
    REQUIRE(bad.getFile().replaceWithText("not a licence"));
    const juce::StringArray dropped{bad.getFile().getFullPathName()};
    screens.fileDragEnter(dropped, 10, 10);
    screens.filesDropped(dropped, 10, 10);
    CHECK_FALSE(shows(screens, "Drop to load the licence file"));
    REQUIRE(waitFor([&] {
        return shows(screens, "Save a request file first") ||
               shows(screens, "That file couldn't be read") ||
               shows(screens, "That licence file doesn't answer");
    }));
    CHECK(controller.view().snapshot.state == LicenseState::Unlicensed);
    fitsAndSnapshot(screens, "dropped-a-bad-file");
}

// Every state Buy and Renew appear in fits the licence window (480 by 400) and the size the
// guide gives an editor's screen (620 by 320): nothing overlaps, nothing falls off the edge.
TEST_CASE("screens: Buy, Renew and the trial fit the sizes the screens are shown at", "[screens]") {
    for (const auto& size : {std::pair{520, 500}, std::pair{440, 380}}) {
        const int width = size.first;
        const int height = size.second;
        FakeClock server{1'795'780'800};
        FakeClock machine{1'795'780'800};
        FakeApi api{server};
        auto& lic = api.addLicense("SERIAL-1");
        lic.expiresAt = server.nowUnixSeconds() + 3600;
        lic.subscription = true;
        lic.paidThrough = lic.expiresAt;
        api.trialSeconds = std::int64_t{30} * 86'400;
        LicenseController controller([&] {
            auto b = std::make_unique<FakeBackend>(api, machine, api);
            b->buy = "https://shop.example.com/emberline";
            return b;
        });
        ActivationComponent screens(controller);
        afterglow::juce_adapter::Branding branding;
        branding.trialIncludes = {"Every preset", "Full quality export", "Stems",
                                  "30 days, no card needed"};
        screens.setBranding(branding);
        screens.setSize(width, height);
        const auto fits = [&](const char* state) {
            waitFor([] { return false; }, 50); // the screen's refresh after the view's
            const auto wrong = misfits(screens);
            INFO(width << " by " << height << ", " << state);
            for (const auto& w : wrong) {
                UNSCOPED_INFO(w);
            }
            CHECK(wrong.empty());
        };
        controller.start();
        REQUIRE(waitFor([&] { return visibleButtonTexts(screens).count("Buy") == 1; }));
        fits("unlicensed");
        pickTab(screens, "Free trial");
        fits("unlicensed, the trial's tab");
        for (auto* child : screens.getChildren()) { // the news box counts with an address
            if (auto* e = dynamic_cast<juce::TextEditor*>(child);
                e != nullptr && e->getTextToShowWhenEmpty().startsWith("Email")) {
                e->setText("me@example.com", true);
            }
        }
        fits("unlicensed, an email typed");
        controller.startTrial("me@example.com");
        REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Trial; }));
        fits("trial");
        controller.deactivate();
        REQUIRE(
            waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
        controller.activate("SERIAL-1");
        REQUIRE(
            waitFor([&] { return controller.view().snapshot.state == LicenseState::Licensed; }));
        server.advance(2 * 3600);
        machine.advance(2 * 3600);
        controller.checkNow();
        REQUIRE(waitFor([&] { return visibleButtonTexts(screens).count("Renew") == 1; }));
        fits("lapsed subscription");
    }
}

// A clock set back makes a paid licence look expired; the headline says to set it right, and
// neither Renew nor Buy sends the customer to pay again.
TEST_CASE("screens: a clock set behind offers no Renew", "[screens]") {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    api.addLicense("SERIAL-1");
    LicenseController controller([&] {
        auto b = std::make_unique<FakeBackend>(api, machine, api);
        b->buy = "https://shop.example.com/emberline";
        return b;
    });
    ActivationComponent screens(controller);
    screens.setSize(520, 500);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    controller.activate("SERIAL-1");
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Licensed; }));
    api.down = true;
    machine.advance(-2 * 86'400);
    controller.checkNow();
    REQUIRE(waitFor([&] { return controller.view().clockBehind; }));
    REQUIRE(waitFor([&] { return shows(screens, "This computer's clock is behind"); }));
    CHECK(visibleButtonTexts(screens).count("Renew") == 0);
    CHECK(visibleButtonTexts(screens).count("Buy") == 0);
}

// A trial's token lasts the offline grace (14 days), so a longer trial used offline past it
// expires on this computer before the trial ends. The screen says it needs a connection, not
// that it ended, and Check now brings it back with the days it has left.
TEST_CASE("screens: a trial offline past the grace needs a connection, not a purchase",
          "[screens]") {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    api.trialSeconds = std::int64_t{30} * 86'400;
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, machine, api); });
    ActivationComponent screens(controller);
    screens.setSize(520, 500);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    controller.startTrial("me@example.com");
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Trial; }));
    api.down = true;
    server.advance(15 * 86'400);
    machine.advance(15 * 86'400);
    controller.checkNow();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Expired; }));
    REQUIRE(waitFor([&] { return shows(screens, "Your trial needs a connection"); }));
    CHECK(visibleButtonTexts(screens).count("Check now") == 1);
    CHECK(visibleButtonTexts(screens).count("Start trial") == 0);
    fitsAndSnapshot(screens, "trial-offline");

    api.down = false;
    button(screens, "Check now").onClick();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Trial; }));
    CHECK(waitFor([&] { return shows(screens, "Trial: 15 days left"); }));

    // Past the trial's own end, offline again: it has ended, and Check now goes.
    api.down = true;
    server.advance(16 * 86'400);
    machine.advance(16 * 86'400);
    controller.checkNow();
    REQUIRE(waitFor([&] { return shows(screens, "Your trial has ended"); }));
    CHECK(visibleButtonTexts(screens).count("Check now") == 0);
}

// The trial tab's news box: unticked, and sent with the email only once ticked. It shows from
// the start (the design keeps the tab's height steady); without an address there is nothing to
// send it with.
TEST_CASE("screens: the trial's news box comes with an email, unticked, sent only when ticked",
          "[screens]") {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, machine, api); });
    ActivationComponent screens(controller);
    screens.setSize(520, 500);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    pickTab(screens, "Free trial");
    juce::ToggleButton* news = nullptr;
    juce::TextEditor* email = nullptr;
    for (auto* child : screens.getChildren()) {
        if (auto* t = dynamic_cast<juce::ToggleButton*>(child);
            t != nullptr && t->getButtonText() == "Also email me news and offers") {
            news = t;
        }
        if (auto* e = dynamic_cast<juce::TextEditor*>(child);
            e != nullptr && e->getTextToShowWhenEmpty().startsWith("Email")) {
            email = e;
        }
    }
    REQUIRE(news != nullptr);
    REQUIRE(email != nullptr);
    CHECK(waitFor([&] { return email->isVisible(); }));
    CHECK(news->isVisible());
    email->setText("me@example.com", true);
    CHECK_FALSE(news->getToggleState());
    fitsAndSnapshot(screens, "trial-offer");
    news->setToggleState(true, juce::sendNotification);
    button(screens, "Start trial").triggerClick();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Trial; }));
    std::string body;
    for (const auto& r : api.requests()) {
        if (r.path == "/v1/client/trials") {
            body = r.body; // the last one: the trial started
        }
    }
    CHECK(body.find("\"marketing_consent\":true") != std::string::npos);
    CHECK(body.find("\"email\":\"me@example.com\"") != std::string::npos);
    // The screens follow the state at their next refresh: wait for it, as for the state.
    CHECK(waitFor([&] { return !news->isVisible(); }));
}
