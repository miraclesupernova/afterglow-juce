// What a test sees of the activation screens: the visible buttons and labels, found by their
// words as a person would find them.
#pragma once

#include "juce_harness.hpp"

#include <catch2/catch_test_macros.hpp>
#include <set>
#include <stdexcept>
#include <vector>

namespace afterglow::test {

/// The component refreshes on the controller's change message, which comes after the view
/// has changed: a check right after waitFor() on the view can see the old screen (seen on a
/// loaded Windows VM), so checks wait for the buttons too.
/// "Copy diagnostics" is on every screen; the counts and sets below are of the licence's own
/// actions, which change with its state.
inline bool licenceAction(juce::Component* child) {
    auto* b = dynamic_cast<juce::TextButton*>(child);
    return b != nullptr && b->isVisible() &&
           b->getButtonText() != afterglow::juce_adapter::kCopyDiagnosticsLabel;
}

/// c's visible children of type T.
template <typename T> std::vector<T*> visible(juce::Component& c) {
    std::vector<T*> out;
    for (auto* child : c.getChildren()) {
        if (auto* t = dynamic_cast<T*>(child); t != nullptr && t->isVisible()) {
            out.push_back(t);
        }
    }
    return out;
}

inline int visibleButtons(juce::Component& c) {
    int n = 0;
    for (auto* child : c.getChildren()) {
        n += licenceAction(child) ? 1 : 0;
    }
    return n;
}

/// The window's visible button with text, to click as a person would: in the window or in a
/// sheet over it.
inline juce::TextButton* findButton(juce::Component& c, const juce::String& text) {
    for (auto* child : c.getChildren()) {
        if (!child->isVisible()) {
            continue;
        }
        if (auto* b = dynamic_cast<juce::TextButton*>(child);
            b != nullptr && b->getButtonText() == text) {
            return b;
        }
        if (auto* inner = findButton(*child, text)) {
            return inner;
        }
    }
    return nullptr;
}

/// The visible button with text, else the window's own button with it however it shows: a
/// test may click twice before the screen catches up.
inline juce::Button& button(juce::Component& c, const juce::String& text) {
    if (auto* b = findButton(c, text)) {
        return *b;
    }
    for (auto* child : c.getChildren()) {
        if (auto* b = dynamic_cast<juce::TextButton*>(child);
            b != nullptr && b->getButtonText() == text) {
            return *b;
        }
    }
    FAIL("no button " << text);
    throw std::logic_error("unreachable");
}

/// The segmented control's segments, in order: the ways to activate on offer.
inline juce::StringArray tabNames(juce::Component& c) {
    juce::StringArray out;
    for (auto* child : c.getChildren()) {
        if (dynamic_cast<afterglow::juce_adapter::detail::SegmentedControl*>(child) != nullptr &&
            child->isVisible()) {
            for (auto* segment : child->getChildren()) {
                out.add(segment->getName());
            }
        }
    }
    return out;
}

/// Picks a tab by its words, as a click on it would.
inline void pickTab(juce::Component& c, const juce::String& name) {
    for (auto* child : c.getChildren()) {
        if (auto* tabs = dynamic_cast<afterglow::juce_adapter::detail::SegmentedControl*>(child)) {
            const int at = tabNames(c).indexOf(name);
            REQUIRE(at >= 0);
            tabs->select(at, true);
            return;
        }
    }
    FAIL("no tabs");
}

/// The texts of the visible buttons, in no order.
inline std::set<juce::String> visibleButtonTexts(juce::Component& c) {
    std::set<juce::String> out;
    for (auto* child : c.getChildren()) {
        if (licenceAction(child)) {
            out.insert(dynamic_cast<juce::TextButton*>(child)->getButtonText());
        }
    }
    return out;
}

/// Whether a visible label's text starts with prefix.
inline bool shows(juce::Component& c, const juce::String& prefix) {
    for (auto* child : c.getChildren()) {
        if (auto* l = dynamic_cast<juce::Label*>(child); l != nullptr && l->isVisible()) {
            if (l->getText().startsWith(prefix)) {
                return true;
            }
        }
    }
    return false;
}

/// What doesn't fit, each named by its text: a visible part with no room (layouts squeeze
/// rather than overlap), a button narrower than its words, a part outside the screen, or two
/// parts on top of one another. Empty when the layout fits.
inline std::vector<juce::String> misfits(juce::Component& c) {
    const auto name = [](juce::Component* x) {
        if (auto* b = dynamic_cast<juce::Button*>(x)) {
            return "button '" + b->getButtonText() + "'";
        }
        if (auto* l = dynamic_cast<juce::Label*>(x)) {
            return "label '" + l->getText().upToFirstOccurrenceOf("\n", false, false) + "'";
        }
        if (auto* e = dynamic_cast<juce::TextEditor*>(x)) {
            return "field '" + e->getTextToShowWhenEmpty() + "'";
        }
        return juce::String("a part");
    };
    std::vector<juce::Component*> shown;
    for (auto* child : c.getChildren()) {
        // An empty label draws nothing, wherever it sits; the confirm sheet is meant to lie
        // over the window, and its own parts are checked where it is shown.
        auto* l = dynamic_cast<juce::Label*>(child);
        const bool sheet =
            dynamic_cast<afterglow::juce_adapter::detail::ConfirmSheet*>(child) != nullptr;
        if (child->isVisible() && !sheet && (l == nullptr || l->getText().isNotEmpty())) {
            shown.push_back(child);
        }
    }
    std::vector<juce::String> out;
    for (auto* x : shown) {
        if (x->getBounds().isEmpty()) {
            out.push_back(name(x) + " has no room");
        } else if (auto* b = dynamic_cast<juce::TextButton*>(x);
                   b != nullptr && b->getWidth() < b->getBestWidthForHeight(b->getHeight())) {
            out.push_back(name(x) + " is narrower than its words");
        }
    }
    for (std::size_t i = 0; i < shown.size(); ++i) {
        if (!c.getLocalBounds().contains(shown[i]->getBounds())) {
            out.push_back(name(shown[i]) + " is outside the screen");
        }
        for (std::size_t j = i + 1; j < shown.size(); ++j) {
            if (shown[i]->getBounds().intersects(shown[j]->getBounds())) {
                out.push_back(name(shown[i]) + " overlaps " + name(shown[j]));
            }
        }
    }
    return out;
}

/// What is drawn short, ending in "...": a headline, a product line or a tick box's words wider
/// than their room, or a link's. misfits() doesn't look at these.
inline std::vector<juce::String> cutOff(juce::Component& c) {
    using afterglow::juce_adapter::TextRole;
    std::vector<juce::String> out;
    for (auto* child : c.getChildren()) {
        if (!child->isVisible()) {
            continue;
        }
        if (auto* l = dynamic_cast<afterglow::juce_adapter::detail::ScreenLabel*>(child)) {
            const bool oneLine = l->role() == TextRole::Headline || l->role() == TextRole::Eyebrow;
            if (oneLine && l->naturalWidth() > l->getWidth()) {
                out.push_back("label '" + l->getText() + "' is cut off");
            }
        } else if (auto* t = dynamic_cast<juce::ToggleButton*>(child)) {
            juce::ToggleButton whole(t->getButtonText());
            whole.setLookAndFeel(&t->getLookAndFeel());
            whole.changeWidthToFitText();
            if (whole.getWidth() > t->getWidth()) {
                out.push_back("tick box '" + t->getButtonText() + "' is cut off");
            }
            whole.setLookAndFeel(nullptr);
        }
    }
    return out;
}

/// Checks the screen fits (misfits() is empty), then writes its snapshot: every state a test
/// draws is laid out right, not only looked at.
inline void fitsAndSnapshot(juce::Component& c, const char* name) {
    INFO("screen " << name << ", " << c.getWidth() << " by " << c.getHeight());
    const auto wrong = misfits(c);
    for (const auto& w : wrong) {
        UNSCOPED_INFO(w);
    }
    CHECK(wrong.empty());
    snapshot(c, name);
}

} // namespace afterglow::test
