// keepTypingInReaper(): what JUCE's view answers REAPER while a text field is typed in, and
// nobody else ever.
#include "desktop_session.hpp"
#include "feedback_server.hpp"

#include <afterglow_juce/afterglow_juce.h>
#include <catch2/catch_test_macros.hpp>

#if JUCE_MAC
#include <objc/message.h>
#include <objc/runtime.h>

using afterglow::juce_adapter::detail::answerForTyping;
using afterglow::juce_adapter::detail::Asker;

namespace {

template <typename Result, typename... Args>
Result tell(void* receiver, const char* selector, Args... args) {
    using Send = Result (*)(id, SEL, Args...);
    return reinterpret_cast<Send>(objc_msgSend)(static_cast<id>(receiver),
                                                sel_registerName(selector), args...);
}

/// Makes a key press the event the application is handling.
void handleKey(unsigned long modifiers) {
    struct Point {
        double x, y;
    };
    void* app = tell<id>(objc_getClass("NSApplication"), "sharedApplication");
    const id c = tell<id>(objc_getClass("NSString"), "stringWithUTF8String:", "c");
    const id event = tell<id>(
        objc_getClass("NSEvent"),
        "keyEventWithType:location:modifierFlags:timestamp:windowNumber:context:characters:"
        "charactersIgnoringModifiers:isARepeat:keyCode:",
        10UL, Point{0, 0}, modifiers, 0.0, 0L, id{}, c, c, BOOL{NO},
        static_cast<unsigned short>(8));
    tell<void>(app, "postEvent:atStart:", event, BOOL{YES});
    const id mode =
        tell<id>(objc_getClass("NSString"), "stringWithUTF8String:", "kCFRunLoopDefaultMode");
    tell<id>(app, "nextEventMatchingMask:untilDate:inMode:dequeue:", 1ULL << 10, id{}, mode,
             BOOL{YES});
}

bool isA(void* view, const char* className) {
    using Ask = BOOL (*)(id, SEL, Class);
    return reinterpret_cast<Ask>(objc_msgSend)(static_cast<id>(view),
                                               sel_registerName("isKindOfClass:"),
                                               objc_getClass(className)) != NO;
}

template <Asker who> Asker askedBy(const void*) {
    return who;
}
bool aShortcut() {
    return true;
}
bool anotherKey() {
    return false;
}

struct Window final : juce::Component {
    Window() {
        setSize(200, 100);
        text.setBounds(0, 0, 200, 40);
        button.setBounds(0, 50, 200, 40);
        button.setWantsKeyboardFocus(true);
        addAndMakeVisible(text);
        addAndMakeVisible(button);
        addToDesktop(0);
        setVisible(true);
    }
    juce::TextEditor text;
    juce::Component button;
};

} // namespace

/// REAPER's own, by name: whether child is a view in parent. This one asks only the first part.
struct HWND__;
bool IsChild(HWND__* parent, HWND__* child);
__attribute__((noinline)) bool IsChild(HWND__*, HWND__* child) {
    using Ask = BOOL (*)(id, SEL, Class);
    const volatile BOOL answer = reinterpret_cast<Ask>(objc_msgSend)(
        reinterpret_cast<id>(child), sel_registerName("isKindOfClass:"), objc_getClass("NSView"));
    return answer != NO;
}

TEST_CASE("typing: the view is a text field to the host, only while one is typed in", "[window]") {
    Window window;
    void* view = window.getPeer()->getNativeHandle();
    CHECK_FALSE(isA(view, "NSTextField"));

    answerForTyping(window.text, askedBy<Asker::Host>, aShortcut);
    answerForTyping(window.text, askedBy<Asker::Host>, aShortcut);
    CHECK(isA(view, "NSView"));
    CHECK(isA(view, "NSObject"));
    CHECK_FALSE(isA(view, "NSButton"));

    window.toFront(true);
    window.text.grabKeyboardFocus();
    if (juce::Component::getCurrentlyFocusedComponent() != &window.text) {
        afterglow::test::needsDesktop("this session gives a window no keyboard");
    }
    CHECK(isA(view, "NSTextField"));
    CHECK_FALSE(isA(view, "NSTextView")); // REAPER would then use it as one
    {
        Window other; // it may take the keyboard as it opens: only one of the two has it
        CHECK_FALSE(
            (isA(view, "NSTextField") && isA(other.getPeer()->getNativeHandle(), "NSTextField")));
    }

    window.toFront(true);
    window.button.grabKeyboardFocus();
    CHECK_FALSE(isA(view, "NSTextField")); // the space bar is the host's again

    window.text.grabKeyboardFocus();
    answerForTyping(window.text, askedBy<Asker::Other>, aShortcut); // the system asks
    CHECK_FALSE(isA(view, "NSTextField"));
}

TEST_CASE("typing: the host's window doesn't find the view for a shortcut in a field", "[window]") {
    Window window;
    void* view = window.getPeer()->getNativeHandle();
    answerForTyping(window.text, askedBy<Asker::HostSearch>, aShortcut);
    window.toFront(true);
    window.button.grabKeyboardFocus();
    CHECK(isA(view, "NSView")); // the shortcuts are the host's
    window.text.grabKeyboardFocus();
    if (juce::Component::getCurrentlyFocusedComponent() != &window.text) {
        afterglow::test::needsDesktop("this session gives a window no keyboard");
    }
    CHECK_FALSE(isA(view, "NSView"));
    CHECK(isA(view, "NSTextField"));
    CHECK(isA(view, "NSObject"));

    answerForTyping(window.text, askedBy<Asker::HostSearch>, anotherKey); // Return, say
    CHECK(isA(view, "NSView"));
    answerForTyping(window.text, askedBy<Asker::Host>, aShortcut);
    CHECK(isA(view, "NSView"));
    answerForTyping(window.text, askedBy<Asker::Other>, aShortcut);
    CHECK(isA(view, "NSView"));
}

TEST_CASE("typing: outside REAPER nothing changes", "[window]") {
    Window window;
    CHECK_FALSE(afterglow::juce_adapter::detail::hostFacts().reaper);
    afterglow::juce_adapter::keepTypingInReaper(window.text);
    CHECK_FALSE(isA(window.getPeer()->getNativeHandle(), "NSTextField"));
}

// As in REAPER: this program is the application whose code asks, by a function of the name
// REAPER's has, and the key is an event of the system's.
TEST_CASE("typing: the feedback form's fields, as REAPER asks", "[window]") {
    auto& facts = afterglow::juce_adapter::detail::hostFacts();
    facts.reaper = true;
    const juce::ScopeGuard put{[&facts] { facts.reaper = false; }};
    afterglow::test::FeedbackServer server;
    afterglow::juce_adapter::PluginFeedback feedback(server.ports());
    feedback.open();
    juce::MessageManager::getInstance()->runDispatchLoopUntil(150);
    auto* typed =
        dynamic_cast<juce::TextInputTarget*>(juce::Component::getCurrentlyFocusedComponent());
    if (typed == nullptr) {
        afterglow::test::needsDesktop("this session gives a window no keyboard");
    }
    auto* view = static_cast<HWND__*>(feedback.window().getPeer()->getNativeHandle());
    constexpr unsigned long kCommand = 1UL << 20;
    handleKey(0);
    CHECK(isA(view, "NSTextField")); // space types
    CHECK(IsChild(nullptr, view));   // Return is the field's
    handleKey(kCommand);
    CHECK_FALSE(IsChild(nullptr, view)); // Cmd+C is the field's
    CHECK(isA(view, "NSView"));          // but a view to the rest of the host
}
#endif
