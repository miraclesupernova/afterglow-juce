// The licence window's focus ring follows the last input: it shows once the keyboard is used,
// and not after a click, wherever in the window the click lands and wherever the focus goes
// next (a field the click's action focused, say).
//
// The clicks go through the window's peer as the system sends them, so these need a session
// that delivers them (not a locked or sleeping screen) and, for a focus to move, the test
// process in front; where it isn't, they skip rather than pass.
#include "desktop_session.hpp"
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

// Not on Linux: there the X server can hand the focus to the window at any moment (the CI's has
// no window manager), so the field-focus test checks only that the field stays in place.
#if defined(JUCE_LINUX) && JUCE_LINUX
constexpr bool kFieldFocusChecked = false;
#else
constexpr bool kFieldFocusChecked = true;
#endif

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
            needsDesktop("the session delivers no mouse events to the window");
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
            needsDesktop("the session delivers no mouse events to the window");
        }
        // The link took the window to the serial field (where the keyboard focus lands after a
        // synthetic click depends on the platform and JUCE version; the routes tests cover the
        // field). What matters here: the click hid the ring, though its action moved the focus.
        bool fieldShowing = false;
        for (auto* c : s.getChildren()) {
            fieldShowing =
                fieldShowing || (dynamic_cast<juce::TextEditor*>(c) != nullptr && c->isShowing());
        }
        CHECK(fieldShowing);
        CHECK_FALSE(ringShows(s));
    });
}

// Every key typed in a field refreshes the window (the news box counts with an address, a serial
// is tidied as it is typed). The refresh must leave the field alone: hidden and shown again, it
// lost the keyboard focus after one key, and any text still being composed with it.
TEST_CASE("focus: a field keeps the focus through the refresh each key makes", "[screens][focus]") {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, machine, api); });
    ActivationComponent screens(controller);
    screens.setSize(520, 500);
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    screens.addToDesktop(0);
    screens.setVisible(true);
    // The field's focus is checked only while the window has the system's. The system gives it
    // in its own time: on X (Linux CI's server has no window manager) the window's focus arrives
    // after the window is shown, and JUCE then focuses the window itself, taking the focus from
    // any field given it before. So the window's focus first, and the fields' after it.
    const auto windowFocused = [&] {
        auto* peer = screens.getPeer();
        return peer != nullptr && peer->isFocused();
    };
    screens.toFront(true);
    waitFor(windowFocused, 2'000);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(100); // the focus events after it

    struct Flips : juce::ComponentListener {
        int count = 0;
        void componentVisibilityChanged(juce::Component&) override { ++count; }
    };
    // The one field the tab shows (the serial on Activate, the email on Free trial).
    const auto typeInto = [&](const juce::String& tab, const juce::String& typed) {
        pickTab(screens, tab);
        juce::TextEditor* field = nullptr;
        REQUIRE(waitFor([&] {
            for (auto* c : screens.getChildren()) {
                if (auto* e = dynamic_cast<juce::TextEditor*>(c); e != nullptr && e->isShowing()) {
                    field = e;
                }
            }
            return field != nullptr;
        }));
        Flips flips;
        field->addComponentListener(&flips);
        // Given the focus until it stays: on X a late focus event for the window can still
        // arrive, and JUCE answers it by focusing the window itself.
        for (int i = 0; i < 5; ++i) {
            field->grabKeyboardFocus();
            juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
            if (field->hasKeyboardFocus(false)) {
                break;
            }
        }
        bool checked = kFieldFocusChecked && field->hasKeyboardFocus(false);
        for (const auto ch : typed) {
            field->insertTextAtCaret(juce::String::charToString(ch));
            juce::MessageManager::getInstance()->runDispatchLoopUntil(20); // its refresh
            CHECK(flips.count == 0); // never hidden and shown again: the cause, in any session
            if (checked && windowFocused()) {
                CHECK(field->hasKeyboardFocus(false));
            } else {
                checked = false;
            }
        }
        field->removeComponentListener(&flips);
        CHECK(field->isShowing());
        return checked;
    };
    const bool emailFocused = typeInto("Free trial", "me@example.com");
    const bool serialFocused = typeInto("Activate", "ABCD");
    screens.removeFromDesktop();
    if (!emailFocused || !serialFocused) {
        needsDesktop("the session kept no keyboard focus on the window: the fields stayed in "
                     "place, but their focus is unchecked");
    }
}

// A release run sets the variable so that none of the tests above can pass by not running.
TEST_CASE("desktop: AFTERGLOW_SDK_DESKTOP_REQUIRED turns a skip into a failure", "[desktop]") {
    using afterglow::test::desktopRequired;
    CHECK_FALSE(desktopRequired(nullptr));
    CHECK_FALSE(desktopRequired(""));
    CHECK_FALSE(desktopRequired("0"));
    CHECK(desktopRequired("1"));
    CHECK(desktopRequired("true"));
}
