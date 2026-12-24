// FloatWithHost: the SDK's windows stay reachable where the host floats plugin windows.
#include "feedback_server.hpp"

#include <afterglow_juce/afterglow_juce.h>
#include <catch2/catch_test_macros.hpp>

using afterglow::juce_adapter::detail::FloatWithHost;

namespace {

struct Window final : juce::TopLevelWindow {
    Window() : juce::TopLevelWindow("w", false) {}
};

} // namespace

TEST_CASE("float: above the plugin while the host is in front, and only then", "[window]") {
    Window window;
    bool inFront = true;
    FloatWithHost floats(window, [] { return true; }, [&] { return inFront; });
    CHECK_FALSE(window.isAlwaysOnTop());

    floats.opening();
    window.setVisible(true);
    CHECK(window.isAlwaysOnTop());
    CHECK(floats.isFollowing());

    inFront = false; // the browser, to sign in: never covered
    floats.follow();
    CHECK_FALSE(window.isAlwaysOnTop());
    inFront = true;
    floats.follow();
    CHECK(window.isAlwaysOnTop());

    window.setVisible(false);
    floats.follow();
    CHECK_FALSE(floats.isFollowing());
    floats.opening();
    CHECK(floats.isFollowing());
}

TEST_CASE("float: nothing in a host that doesn't float plugins", "[window]") {
    Window window;
    FloatWithHost floats(window, [] { return false; }, [] { return true; });
    floats.opening();
    window.setVisible(true);
    CHECK_FALSE(window.isAlwaysOnTop());
    CHECK_FALSE(floats.isFollowing());
}

// Which host it is, is JUCE's to say and tried by hand; here the windows are told.
TEST_CASE("float: the SDK's windows open above the plugin in Pro Tools", "[window]") {
    auto& facts = afterglow::juce_adapter::detail::hostFacts();
    CHECK_FALSE(facts.floatsPlugins); // this test program is in no host
    for (const bool inProTools : {true, false}) {
        facts.floatsPlugins = inProTools;
        afterglow::test::FeedbackServer server;
        afterglow::juce_adapter::FeedbackOutbox outbox(server.ports());
        afterglow::juce_adapter::FeedbackWindow feedback(outbox);
        feedback.open();
        CHECK(feedback.isAlwaysOnTop() == inProTools);

        afterglow::juce_adapter::LicenseController controller;
        afterglow::juce_adapter::ActivationWindow licence(controller);
        licence.open();
        CHECK(licence.isAlwaysOnTop() == inProTools);
    }
}
