/// @file HostTyping.h
/// Typing in a plugin's editor in REAPER on a Mac. There REAPER keeps the space bar for its
/// transport, and the FX window's shortcuts (Cmd+A, Cmd+C, Cmd+V...) for its list of effects,
/// since JUCE draws its own text fields and REAPER doesn't see one.
#pragma once

namespace afterglow::juce_adapter {

/// Lets the user type in a text field of yours in REAPER on macOS as in any other host, where
/// the space bar would start playback, and Cmd+C copy the effect instead of the text. Call it
/// from the field's focusGained(); again does no harm. It covers every text field in the same
/// window, and only while one has the keyboard: otherwise the keys are still REAPER's. Does
/// nothing in another host or on another system. The SDK's own screens and form call it
/// themselves. Message thread.
void keepTypingInReaper(juce::Component& field);

namespace detail {

/// Whose code asked a view what it is.
enum class Asker {
    other,      ///< the system's, or a plugin's
    host,       ///< the host's
    hostSearch, ///< the host's, looking for the window a view is in
};

/// What keepTypingInReaper() does once it is in REAPER. whoAsks: whose code is at an address;
/// inShortcut: whether a Cmd shortcut is being handled. Tests give their own.
void answerForTyping(juce::Component& field, Asker (*whoAsks)(const void* caller),
                     bool (*inShortcut)());

} // namespace detail
} // namespace afterglow::juce_adapter
