// The licence window's focus ring follows the last input: it shows once the keyboard is used,
// and not after a click, wherever in the window the click lands and wherever the focus goes
// next (a field the click's action focused, say).
//
// The clicks go through the window's peer as the system sends them, so these need a session
// that delivers them (not a locked or sleeping screen) and, for a focus to move, the test
// process in front; where it isn't, they skip rather than pass.
#include "juce_harness.hpp"
#include "screen_probe.hpp"

#include <catch2/catch_test_macros.hpp>
#include <functional>

using afterglow::juce_adapter::ActivationComponent;
using afterglow::juce_adapter::Branding;
using afterglow::juce_adapter::forEachScreenState;
using afterglow::juce_adapter::ScreenPreviewOptions;
using afterglow::juce_adapter::SkinLookAndFeel;
using namespace afterglow::test;

namespace {

/// The screens in one made-up state, on the desktop (a peer to send the mouse through).
void onDesktop(const char* wanted, const std::function<void(ActivationComponent&)>& check) {
    ScreenPreviewOptions o;
    o.sizes = {{520, 500}};
    bool seen = false;
    forEachScreenState(Branding{}, o, [&](const juce::String& state, ActivationComponent& s) {
        if (state == wanted) {
            seen = true;
            s.addToDesktop(0);
            s.setVisible(true);
            check(s);
            s.removeFromDesktop();
        }
    });
    REQUIRE(seen);
}

bool ringShows(ActivationComponent& s) {
    return dynamic_cast<const SkinLookAndFeel&>(s.getLookAndFeel()).focusVisible();
}

/// A click at c's centre, through the window's peer as the system sends it. False if it
/// never reached c (the session isn't delivering events to the window).
bool click(ActivationComponent& s, juce::Component& c) {
    struct Probe : juce::MouseListener {
        bool down = false;
        void mouseDown(const juce::MouseEvent&) override { down = true; }
    } probe;
    c.addMouseListener(&probe, false);
    auto* peer = s.getPeer();
    REQUIRE(peer != nullptr);
    const auto at = s.getLocalPoint(&c, c.getLocalBounds().getCentre()).toFloat();
    const auto send = [&](juce::ModifierKeys mods) {
        peer->handleMouseEvent(juce::MouseInputSource::InputSourceType::touch, at, mods,
                               juce::MouseInputSource::defaultPressure,
                               juce::MouseInputSource::defaultOrientation,
                               juce::Time::currentTimeMillis());
    };
    send(juce::ModifierKeys().withFlags(juce::ModifierKeys::leftButtonModifier));
    send(juce::ModifierKeys());
    juce::MessageManager::getInstance()->runDispatchLoopUntil(50); // the focus callbacks
    c.removeMouseListener(&probe);
    return probe.down;
}

void pressTab(ActivationComponent& s) {
    s.keyPressed(juce::KeyPress(juce::KeyPress::tabKey));
    s.moveKeyboardFocusToSibling(true);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(50);
}

} // namespace

TEST_CASE("focus: a click on any part hides the ring, a key shows it", "[screens][focus]") {
    onDesktop("unlicensed", [](ActivationComponent& s) {
        pressTab(s);
        CHECK(ringShows(s));
        juce::Component* field = nullptr;
        for (auto* c : s.getChildren()) {
            if (dynamic_cast<juce::TextEditor*>(c) != nullptr && c->isShowing()) {
                field = c;
            }
        }
        REQUIRE(field != nullptr);
        // A click on a field: the window's own mouseDown never sees it, the field's does.
        if (!click(s, *field)) {
            SKIP("the session delivers no mouse events to the window");
        }
        CHECK_FALSE(ringShows(s));
        pressTab(s);
        CHECK(ringShows(s));
    });
}

// A click whose action moves the focus (the serial link focuses the serial field) is still a
// click: the ring stays hidden until a key is used.
TEST_CASE("focus: a focus a click's action moved shows no ring", "[screens][focus]") {
    onDesktop("trial", [](ActivationComponent& s) {
        pressTab(s);
        REQUIRE(ringShows(s));
        auto& link = button(s, "Activate with your serial");
        if (!click(s, link)) {
            SKIP("the session delivers no mouse events to the window");
        }
        // The link took the window to the serial field. Whether the field also has the keyboard
        // focus depends on the window being the system's active one, which a headless session
        // (CI's virtual display) may not grant, and on X11 the focus arrives a moment later, as
        // an event: wait for it, and check it only where it came.
        bool fieldShowing = false;
        for (auto* c : s.getChildren()) {
            fieldShowing =
                fieldShowing || (dynamic_cast<juce::TextEditor*>(c) != nullptr && c->isShowing());
        }
        CHECK(fieldShowing);
        const auto until = juce::Time::getMillisecondCounter() + 1000;
        while (juce::Component::getCurrentlyFocusedComponent() == nullptr &&
               juce::Time::getMillisecondCounter() < until) {
            juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
        }
        if (auto* focused = juce::Component::getCurrentlyFocusedComponent()) {
            CHECK(dynamic_cast<juce::TextEditor*>(focused) != nullptr); // not another control
        } else {
            WARN("the window was never given the keyboard focus: the field's focus not checked");
        }
        CHECK_FALSE(ringShows(s));
    });
}
