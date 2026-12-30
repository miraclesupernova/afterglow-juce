/// @file Messages.h
/// The words the activation screens show: a headline for the licence's state, and a sentence
/// for a command's outcome. Kept apart from the component so a plugin can reuse or replace
/// them, and so they are tested without a UI. Each takes the words to use, English unless
/// given a translation (ScreenText.h).
#pragma once

namespace afterglow::juce_adapter {

struct View;

/// One line for where the licence stands, e.g. "Trial: 9 days left". nowUnix dates it.
juce::String headline(const View& view, std::int64_t nowUnix,
                      const ScreenText& text = ScreenText::english());

/// What the customer should know about a command's outcome; empty when there is nothing to
/// say (Idle, or a success the headline already shows).
juce::String outcomeMessage(const Outcome& outcome, const ScreenText& text = ScreenText::english());

/// How the customer's last action went, kept on screen until the next one: a success says
/// what it did ("Checked with the licence server at 14:32: ..."), anything else is
/// outcomeMessage(). Empty before the first action.
juce::String resultMessage(const View& view, const ScreenText& text = ScreenText::english());

/// What the licence means on this computer right now, under the headline: how a floating
/// seat behaves, a borrow's end, what a subscription paid for (or that it is owned), when it
/// was last checked; then the licence ID, for support.
juce::String detailsLine(const View& view, std::int64_t nowUnix,
                         const ScreenText& text = ScreenText::english());

/// The first second after nowUnix at which the screens' words or buttons for this view change
/// with time alone (a trial's day left, a borrow's end, a borrow read as a renewing seat in
/// its last day); kNever if none. The controller publishes again then, so the screens, which
/// date everything by View::nowUnix, never show a stale moment.
std::int64_t nextScreenChange(const View& view, std::int64_t nowUnix);

/// What the last update check offers, for the line under the details: "Version 1.4.0 is
/// available." or "Version 2.0.0 is out; your licence's updates ended before it.", with the
/// button's label beside it ("Download 1.4.0", "See upgrade"). A trial's update, with no
/// installer, is "Version 1.4.0 is available from the seller.", with "Buy to update" when the
/// build has a buy link and no button otherwise. Both empty when nothing is offered.
struct UpdateLine {
    juce::String text;
    juce::String button;
};
UpdateLine updateLine(const View& view, const ScreenText& text = ScreenText::english());

/// A date as the window writes it, "9 Dec 2026", in text's words.
juce::String formatDate(std::int64_t unixSeconds, const ScreenText& text = ScreenText::english());
/// A date and time, "9 Dec 2026 18:15".
juce::String formatDateTime(std::int64_t unixSeconds,
                            const ScreenText& text = ScreenText::english());

namespace detail {

/// What the window says while the licence server won't check a licence for this build, by
/// View::serviceProblem: too old, an answer it can't verify, or refused for another reason.
struct ServiceWords {
    Msg details;      ///< A line, in the details and the notice. {code}.
    Msg calloutUntil; ///< While the licence in hand still plays. {product}, {code}, {date}.
    Msg callout;      ///< Once it doesn't. {product}, {code}.
};
ServiceWords serviceWords(const std::string& serviceProblem);

} // namespace detail

} // namespace afterglow::juce_adapter
