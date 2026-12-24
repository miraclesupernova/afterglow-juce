// keepTypingInReaper(): typing in REAPER. Included by afterglow_juce.cpp.
//
// REAPER (7.86, for VST3 and Audio Units alike) takes keys from a plugin in two places, and in
// both it asks the view with the keyboard what it is:
//
// - The FX window's shortcuts go to its list of effects when that view is in the window, which
//   REAPER's IsChild() finds out, asking first whether it is an NSView. For a Cmd shortcut
//   JUCE's view says no, and the FX window leaves the key alone. Other keys need its yes:
//   without it, Return takes the keyboard from the field. If REAPER's function had another
//   name, nothing would change.
// - Then the space bar goes to the transport, unless the view, or one around it, is an
//   NSTextField. JUCE's view says it is one.
//
// It says so to REAPER's own code alone, since AppKit would act on it, and only while a JUCE
// text field has the keyboard. JUCE makes a view class for each binary, so no other plugin's
// views are touched.

#if JUCE_MAC
#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <pthread.h>
#include <string_view>
#endif

namespace afterglow::juce_adapter {

#if JUCE_MAC
namespace {

// Message thread.
detail::Asker (*askerAt)(const void* caller) = nullptr;
bool (*handlingShortcut)() = nullptr;

bool isTypedIn(id view) {
    auto* focused = juce::Component::getCurrentlyFocusedComponent();
    if (dynamic_cast<juce::TextInputTarget*>(focused) == nullptr) {
        return false;
    }
    const auto* peer = focused->getPeer();
    return peer != nullptr && peer->getNativeHandle() == (void*)view;
}

/// -[NSObject isKindOfClass:] for JUCE's view.
__attribute__((noinline)) BOOL isKindOfClass(id self, SEL, Class asked) {
    const void* caller = __builtin_return_address(0);
    bool answer = false;
    for (Class c = object_getClass(self); c != nullptr && !answer; c = class_getSuperclass(c)) {
        answer = c == asked;
    }
    static const Class textField = objc_getClass("NSTextField");
    static const Class anyView = objc_getClass("NSView");
    if (asked == nullptr || (asked != textField && asked != anyView) || pthread_main_np() == 0) {
        return answer;
    }
    if (asked == textField) {
        return askerAt(caller) != detail::Asker::other && isTypedIn(self);
    }
    const bool hide =
        handlingShortcut() && askerAt(caller) == detail::Asker::hostSearch && isTypedIn(self);
    return !hide;
}

} // namespace

void detail::answerForTyping(juce::Component& field, Asker (*whoAsks)(const void* caller),
                             bool (*inShortcut)()) {
    const auto* peer = field.getPeer();
    if (peer == nullptr || peer->getNativeHandle() == nullptr) {
        return;
    }
    askerAt = whoAsks;
    handlingShortcut = inShortcut;
    const SEL selector = sel_registerName("isKindOfClass:");
    const Class view = object_getClass((id)peer->getNativeHandle());
    const auto answer = (IMP)isKindOfClass;
    if (class_getMethodImplementation(view, selector) != answer) {
        const Method original = class_getInstanceMethod(view, selector);
        class_replaceMethod(view, selector, answer, method_getTypeEncoding(original));
    }
}
#else
void detail::answerForTyping(juce::Component&, Asker (*)(const void*), bool (*)()) {}
#endif

#if JUCE_MAC
namespace {

/// The host's code is the application itself, not a system library or a plugin.
detail::Asker askerInReaper(const void* address) {
    Dl_info info{};
    if (dladdr(address, &info) == 0 || info.dli_fbase != _dyld_get_image_header(0)) {
        return detail::Asker::other;
    }
    const bool isChild =
        info.dli_sname != nullptr && std::string_view(info.dli_sname) == "_Z7IsChildP6HWND__S0_";
    return isChild ? detail::Asker::hostSearch : detail::Asker::host;
}

bool applicationHandlesShortcut() {
    const id app = reinterpret_cast<id (*)(id, SEL)>(objc_msgSend)(
        (id)objc_getClass("NSApplication"), sel_registerName("sharedApplication"));
    const id event =
        reinterpret_cast<id (*)(id, SEL)>(objc_msgSend)(app, sel_registerName("currentEvent"));
    if (event == nullptr) {
        return false;
    }
    const auto number = [event](const char* name) {
        return reinterpret_cast<unsigned long (*)(id, SEL)>(objc_msgSend)(event,
                                                                          sel_registerName(name));
    };
    const auto type = number("type");
    const bool isKey = type == 10 || type == 11; // NSEventTypeKeyDown, NSEventTypeKeyUp
    return isKey && (number("modifierFlags") & (1UL << 20)) != 0; // NSEventModifierFlagCommand
}

} // namespace

void keepTypingInReaper(juce::Component& field) {
    if (detail::hostFacts().reaper) {
        detail::answerForTyping(field, askerInReaper, applicationHandlesShortcut);
    }
}
#else
void keepTypingInReaper(juce::Component&) {}
#endif

} // namespace afterglow::juce_adapter
