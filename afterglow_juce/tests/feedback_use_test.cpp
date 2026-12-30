// The feedback form in use: typing, keys, focus, closing and coming back, and the window.
#include "desktop_session.hpp"
#include "feedback_server.hpp"
#include "screen_probe.hpp"

#include <catch2/catch_test_macros.hpp>
#include <memory>

using namespace afterglow::test;
using afterglow::juce_adapter::Branding;
using afterglow::juce_adapter::FeedbackComponent;
using afterglow::juce_adapter::FeedbackOutbox;
using afterglow::juce_adapter::PluginFeedback;
using afterglow::juce_adapter::ScreenText;
using Kind = FeedbackOutbox::Kind;
using Problem = FeedbackOutbox::Problem;
using State = FeedbackOutbox::State;

namespace {

/// Counts what a component asks to have drawn again. The component owns it to the end, and is
/// drawn again as it goes, so the count is shared with the test rather than the test's own.
struct Repaints final : juce::CachedComponentImage {
    explicit Repaints(std::shared_ptr<int> n) : count(std::move(n)) {}
    void paint(juce::Graphics&) override {}
    bool invalidateAll() override { return ++*count > 0; }
    bool invalidate(const juce::Rectangle<int>&) override { return ++*count > 0; }
    void releaseResources() override {}
    std::shared_ptr<int> count;
};

void run(int ms) {
    juce::MessageManager::getInstance()->runDispatchLoopUntil(ms);
}

/// The field in place: the message, then the email.
juce::TextEditor& field(FeedbackComponent& form, bool message) {
    for (auto* c : form.getChildren()) {
        if (auto* e = dynamic_cast<juce::TextEditor*>(c);
            e != nullptr && e->isMultiLine() == message) {
            return *e;
        }
    }
    throw std::logic_error("no field");
}

/// A form on the desktop, as an editor or a window shows it.
struct Shown {
    explicit Shown(FeedbackOutbox& outbox) : form(outbox) {
        form.setSize(520, 500);
        parent.setSize(520, 500);
        parent.addAndMakeVisible(form);
        parent.addToDesktop(0);
        parent.setVisible(true);
        run(50); // the focus is given once the window is up
    }
    juce::Component parent;
    FeedbackComponent form;
};

const juce::KeyPress kSendKey(juce::KeyPress::returnKey, juce::ModifierKeys::commandModifier, 0);

} // namespace

TEST_CASE("feedback form: what is typed is the outbox's at once", "[feedback][screens]") {
    FeedbackServer server;
    server.holder = "mira@example.com";
    FeedbackOutbox outbox(server.ports());
    {
        Shown s(outbox);
        CHECK(field(s.form, false).getText() == "mira@example.com"); // the licence holder's
        CHECK_FALSE(findButton(s.form, "Send")->isEnabled());
        field(s.form, true).setText("The meter st");
        pickTab(s.form, "I have an idea");
        field(s.form, false).setText({});
        CHECK(findButton(s.form, "Send")->isEnabled());
    }
    CHECK(outbox.draft() == FeedbackOutbox::Draft{Kind::Idea, "The meter st", {}});
    CHECK(server.connects == 0);
    Shown again(outbox); // closed and opened: all still there, the cleared address too
    CHECK(field(again.form, true).getText() == "The meter st");
    CHECK(field(again.form, false).isEmpty());
    CHECK(tabNames(again.form).size() == 2);
}

// Text in the middle of being edited, or composed, is never set again by a refresh.
TEST_CASE("feedback form: typing keeps the caret and the field", "[feedback][screens]") {
    FeedbackServer server;
    FeedbackOutbox outbox(server.ports());
    Shown s(outbox);
    struct Flips : juce::ComponentListener {
        int count = 0;
        void componentVisibilityChanged(juce::Component&) override { ++count; }
    } flips;
    auto& message = field(s.form, true);
    message.addComponentListener(&flips);
    message.setText("The sticks");
    // JUCE tells of a setText() in its own time.
    REQUIRE(waitFor([&] { return outbox.draft().message == "The sticks"; }));
    message.setCaretPosition(4);
    for (const char* key : {"m", "e", "t", "e", "r", " "}) {
        message.insertTextAtCaret(key);
        run(5);
    }
    CHECK(message.getText() == "The meter sticks");
    CHECK(message.getCaretPosition() == 10);
    CHECK(flips.count == 0);
    message.removeComponentListener(&flips);
}

TEST_CASE("feedback form: sending, and the thanks", "[feedback][screens]") {
    FeedbackServer server;
    server.hold();
    FeedbackOutbox outbox(server.ports());
    Shown s(outbox);
    field(s.form, true).setText("Hello");
    CHECK(s.form.keyPressed(kSendKey));
    CHECK(outbox.state() == State::Sending);
    CHECK(field(s.form, true).isReadOnly());
    CHECK(findButton(s.form, "Sending...") != nullptr);
    CHECK(s.form.keyPressed(kSendKey)); // taken, and nothing sent twice
    server.release();
    REQUIRE(waitFor([&] { return outbox.state() == State::Sent; }));
    CHECK(server.tries() == 1);
    CHECK(shows(s.form, "Message sent"));
    CHECK_FALSE(field(s.form, true).isVisible());
    CHECK(findButton(s.form, "Done") == nullptr); // nothing to close it with
    button(s.form, "Write another").triggerClick();
    REQUIRE(waitFor([&] { return outbox.state() == State::Writing; }));
    CHECK(field(s.form, true).isVisible());
    CHECK(field(s.form, true).isEmpty());
    CHECK_FALSE(field(s.form, true).isReadOnly());
    CHECK(shows(s.form, "Send feedback"));
}

TEST_CASE("feedback form: closed while sending, it shows how it went", "[feedback][screens]") {
    FeedbackServer server;
    server.hold();
    server.answers = {{0, ""}};
    FeedbackOutbox outbox(server.ports());
    auto s = std::make_unique<Shown>(outbox);
    field(s->form, true).setText("Hello");
    s->form.keyPressed(kSendKey);
    REQUIRE(waitFor([&] { return server.tries() == 1; }));
    CHECK(outbox.state() == State::Sending);

    SECTION("back while it still sends, the progress moves") {
        const auto repaints = std::make_shared<int>(0);
        s->parent.setVisible(false); // by the parent: the form isn't told by JUCE
        run(30);
        s->form.setCachedComponentImage(new Repaints(repaints));
        *repaints = 0;
        run(100);
        CHECK(*repaints == 0); // hidden, so still
        s->parent.setVisible(true);
        CHECK(waitFor([&] { return *repaints > 3; }));
        if (s->form.isShowing()) {
            CHECK(findButton(s->form, "Sending...") != nullptr);
        }
    }
    SECTION("a failure after it closed is there when it opens") {
        s.reset();
        server.release();
        REQUIRE(waitFor([&] { return outbox.problem() != Problem::NoProblem; }));
        Shown later(outbox);
        CHECK(shows(later.form, "Not sent yet"));
        CHECK(shows(later.form, "It didn't get through"));
        CHECK(field(later.form, true).getText() == "Hello");
        CHECK(findButton(later.form, "Try again")->isEnabled());
    }
    SECTION("the thanks wait for the user, and are said once") {
        s.reset();
        server.answers = {FeedbackServer::taken()};
        server.release();
        REQUIRE(waitFor([&] { return outbox.state() == State::Sent; }));
        {
            const Shown later(outbox);
        }
        CHECK(outbox.state() == State::Writing);
    }
}

TEST_CASE("feedback form: still while nothing moves", "[feedback][screens]") {
    FeedbackServer server;
    FeedbackOutbox outbox(server.ports());
    Shown s(outbox);
    field(s.form, true).setText("Hello");
    REQUIRE(waitFor([&] { return outbox.canSend(); }));
    juce::Component::unfocusAllComponents(); // a caret blinks, and is JUCE's
    const auto repaints = std::make_shared<int>(0);
    s.form.setCachedComponentImage(new Repaints(repaints));
    const auto still = [&] {
        *repaints = 0;
        run(200);
        return *repaints == 0;
    };
    CHECK(waitFor(still)); // once what opening it started is drawn
    findButton(s.form, "Send")->triggerClick();
    REQUIRE(waitFor([&] { return outbox.state() == State::Sent; }));
    CHECK(waitFor(still)); // once the ring and the tick are drawn
}

// A host plays on space: no key typed in the form may reach it, wherever the focus is.
TEST_CASE("feedback form: keys stay in the form", "[feedback][screens]") {
    FeedbackServer server;
    FeedbackOutbox outbox(server.ports());
    Shown s(outbox);
    const auto key = [](int code, int mods, juce::juce_wchar c) {
        return juce::KeyPress(code, juce::ModifierKeys(mods), c);
    };
    CHECK(s.form.keyPressed(key(juce::KeyPress::spaceKey, 0, ' ')));
    CHECK(s.form.keyPressed(key('A', juce::ModifierKeys::shiftModifier, 'A')));
    CHECK(s.form.keyPressed(key(juce::KeyPress::returnKey, 0, '\r')));
    CHECK(s.form.keyPressed(key(juce::KeyPress::backspaceKey, 0, 8)));
    CHECK(s.form.keyPressed(key(juce::KeyPress::leftKey, 0, 0)));
    CHECK(s.form.keyStateChanged(true));
    CHECK_FALSE(s.form.keyStateChanged(false));
    CHECK_FALSE(s.form.keyPressed(key(juce::KeyPress::tabKey, 0, '\t'))); // JUCE's, to move on
    CHECK_FALSE(s.form.keyPressed(key('S', juce::ModifierKeys::commandModifier, 's')));
    CHECK_FALSE(s.form.keyPressed(key(juce::KeyPress::escapeKey, 0, 27))); // nothing to close

    CHECK_FALSE(field(s.form, true).keyPressed(key(juce::KeyPress::escapeKey, 0, 27))); // so too
    CHECK_FALSE(field(s.form, false).keyPressed(key(juce::KeyPress::escapeKey, 0, 27)));

    // Esc in a field closes once: JUCE offers the key to the field, then to the form. Set with
    // no wait since the Esc above: that one had nothing to close, and must close nothing now.
    int closed = 0;
    s.form.onClose = [&] { ++closed; };
    const juce::KeyPress esc(juce::KeyPress::escapeKey);
    CHECK((field(s.form, true).keyPressed(esc) || s.form.keyPressed(esc)));
    CHECK(waitFor([&] { return closed > 0; }));
    run(50);
    CHECK(closed == 1);

    // Return in the address sends, and stays in the form.
    outbox.setDraft({Kind::Bug, "Hello", {}});
    const juce::KeyPress enter(juce::KeyPress::returnKey);
    CHECK((field(s.form, false).keyPressed(enter) || s.form.keyPressed(enter)));
    CHECK(waitFor([&] { return outbox.state() == State::Sent; }));
    CHECK(server.tries() == 1);
    button(s.form, "Done").triggerClick();
    CHECK(waitFor([&] { return closed == 2; }));

    // Esc and Done close: the form may be deleted by it.
    auto form = std::make_unique<FeedbackComponent>(outbox);
    form->onClose = [&] { form.reset(); };
    CHECK(form->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)));
    REQUIRE(form != nullptr); // not under the key that asked
    CHECK(waitFor([&] { return form == nullptr; }));
}

TEST_CASE("feedback form: Tab goes in reading order", "[feedback][screens]") {
    FeedbackServer server;
    FeedbackOutbox outbox(server.ports());
    outbox.setDraft({Kind::Bug, "Hello", {}});
    FeedbackComponent form(outbox);
    form.setSize(520, 500);
    form.setVisible(true);
    juce::KeyboardFocusTraverser tab;
    juce::Component* kinds =
        visible<afterglow::juce_adapter::detail::SegmentedControl>(form).front();
    CHECK(tab.getNextComponent(kinds) == &field(form, true));
    CHECK(tab.getNextComponent(&field(form, true)) == &field(form, false));
    CHECK(tab.getNextComponent(&field(form, false)) == findButton(form, "Send"));
}

TEST_CASE("feedback form: the keyboard starts in the message", "[feedback][screens][focus]") {
    FeedbackServer server;
    server.answers = {FeedbackServer::error(422, "INVALID_EMAIL")};
    FeedbackOutbox outbox(server.ports());
    PluginFeedback feedback(server.ports());
    feedback.open();
    run(150);
    auto& form = feedback.window().form();
    auto* peer = feedback.window().getPeer();
    if (peer == nullptr || !peer->isFocused()) {
        afterglow::test::needsDesktop("the session gives the window no keyboard focus");
    }
    CHECK(field(form, true).hasKeyboardFocus(true));
    feedback.window().grabKeyboardFocus(); // as JUCE does when the system's word comes late
    CHECK(field(form, true).hasKeyboardFocus(true));
    feedback.outbox().setDraft({Kind::Bug, "Hello", "mira@example.com"});
    CHECK(field(form, true).hasKeyboardFocus(true));
    feedback.outbox().send();
    REQUIRE(waitFor([&] { return feedback.outbox().state() == State::Writing; }));
    CHECK(field(form, false).hasKeyboardFocus(true)); // the address is what to correct
    feedback.outbox().setDraft({Kind::Bug, "Hello", "mira@example.org"});
    server.answers = {FeedbackServer::taken()};
    feedback.outbox().send();
    REQUIRE(waitFor([&] { return feedback.outbox().state() == State::Sent; }));
    CHECK(findButton(form, "Done")->hasKeyboardFocus(true));

    // An answer that comes while the user is elsewhere leaves the keyboard there.
    feedback.outbox().startOver();
    feedback.outbox().setDraft({Kind::Bug, "Another", {}});
    juce::Component::unfocusAllComponents();
    feedback.outbox().send();
    REQUIRE(waitFor([&] { return feedback.outbox().state() == State::Sent; }));
    CHECK_FALSE(form.hasKeyboardFocus(true));
}

TEST_CASE("feedback form: another way when it can't be sent", "[feedback][screens]") {
    FeedbackServer server;
    server.answers = {FeedbackServer::error(403, "FEEDBACK_NOT_ENABLED")};
    juce::String opened, copied;
    const auto fail = [&](FeedbackComponent& form, FeedbackOutbox& outbox) {
        form.setLinkOpener([&](const juce::String& url) { opened = url; });
        form.setClipboard([&](const juce::String& words) { copied = words; });
        form.setSize(520, 500);
        outbox.setDraft({Kind::Idea, "Presets & keys?", {}});
        outbox.send();
        outbox.finishNow();
    };
    FeedbackOutbox outbox(server.ports());
    FeedbackComponent form(outbox);
    fail(form, outbox);
    button(form, "Write an email instead").onClick();
    CHECK(copied == "Presets & keys?");
    CHECK(opened.startsWith("mailto:help@example.com?subject=I%20have%20an%20idea"));
    CHECK_FALSE(opened.contains("Presets")); // a mail link has a limit
    CHECK(shows(form, "Your message is copied: paste it into an email to help@example.com."));

    // A build that gave no address: the text at least.
    server.support.clear();
    opened.clear();
    copied.clear();
    FeedbackOutbox noAddress(server.ports());
    FeedbackComponent other(noAddress);
    fail(other, noAddress);
    button(other, "Copy your message").onClick();
    CHECK(copied == "Presets & keys?");
    CHECK(opened.isEmpty());
}

TEST_CASE("feedback form: another language, half as long again", "[feedback][screens]") {
    ScreenText::Overrides longer;
    for (const auto& e : ScreenText::catalogue()) {
        if (e.id.substr(0, 9) == "feedback.") {
            const juce::String english =
                juce::String::fromUTF8(e.english.data(), static_cast<int>(e.english.size()));
            longer[std::string(e.id)] =
                english + " " +
                juce::String::repeatedString(
                    "xy ", e.id == "feedback.window_title" ? 1 : english.length() / 6)
                    .trim();
        }
    }
    const auto text = std::make_shared<const ScreenText>(longer);
    REQUIRE(text->problems().isEmpty());
    for (const int status : {0, 202, 403, 429}) {
        FeedbackServer server;
        server.answers = {{status, ""}};
        FeedbackOutbox outbox(server.ports());
        FeedbackComponent form(outbox);
        form.setText(text);
        form.setSize(520, 500);
        outbox.setDraft({Kind::Bug, "Hello", "mira@example.com"});
        fitsAndSnapshot(form, "feedback-long-words-writing");
        outbox.send();
        outbox.finishNow();
        fitsAndSnapshot(form, ("feedback-long-words-" + juce::String(status)).toRawUTF8());
    }
}

TEST_CASE("feedback window: opened, closed, opened again", "[feedback][screens]") {
    FeedbackServer server;
    PluginFeedback feedback(server.ports());
    Branding b;
    b.productName = "Meridian";
    b.appearance = Branding::Appearance::Light;
    feedback.setBranding(b);
    CHECK(server.asked == 0); // no window, nothing read yet
    feedback.open();
    auto& window = feedback.window();
    CHECK(window.isVisible());
    CHECK(window.getName() == "Meridian feedback");
    CHECK_FALSE(window.form().skin().theme().dark);
    CHECK(window.form().getWidth() == FeedbackComponent::kWidth);
    field(window.form(), true).setText("Hello");
    window.form().keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
    REQUIRE(waitFor([&] { return !window.isVisible(); }));
    feedback.open();
    CHECK(&feedback.window() == &window);
    CHECK(field(window.form(), true).getText() == "Hello");
}

// The host removes the plugin with the window open and a message on its way.
TEST_CASE("feedback window: goes with the plugin while sending", "[feedback][screens]") {
    FeedbackServer server;
    server.hold();
    {
        PluginFeedback feedback(server.ports());
        feedback.open();
        feedback.outbox().setDraft({Kind::Bug, "Hello", {}});
        feedback.outbox().send();
        run(50);
        CHECK(feedback.outbox().state() == State::Sending);
    }
    run(50);
    CHECK(server.tries() == 1);
}
