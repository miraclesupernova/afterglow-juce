/// @file ScreenModel.h
/// What the licence window shows for a View, decided apart from how it is drawn: the body's
/// kind, the badge on the logo, and a problem's callout. Internal to the window.
#pragma once

namespace afterglow::juce_adapter::detail {

/// The badge on the logo: a tone and an icon, or a spinner; none while not activated.
struct ScreenBadge {
    enum class Tone { none, ok, info, warn, bad };
    Tone tone = Tone::none;
    Icon icon = Icon::none;
    bool spinner = false;
};

/// A problem's callout: its tone, icon and words, and the caption under them (a licence ID
/// and an error code are monospaced spans).
struct ScreenCallout {
    ScreenBadge::Tone tone = ScreenBadge::Tone::warn;
    Icon icon = Icon::warn;
    juce::String text;
    std::vector<ScreenLabel::Span> caption;
};

/// The body the window shows.
enum class ScreenBody {
    tabs,    ///< Not activated: Activate, Free trial, Offline.
    signIn,  ///< A code waiting for approval.
    card,    ///< Licensed, a floating seat or a trial: the licence's card, then updates.
    problem, ///< A callout in its tone, then the state's actions.
};

/// The licence's state as the window sees it: what it shows and why.
struct ScreenModel {
    ScreenBody body = ScreenBody::tabs;
    ScreenBadge badge;
    ScreenCallout callout; ///< For ScreenBody::problem.
    /// A problem in which the plugin can't play (all but the grace period): "Use a different
    /// serial" goes to the tabs, where a serial, signing in and the licence files are.
    bool offersOtherSerial = false;
    /// The product's name for sentences, or the words for an unnamed one.
    juce::String product;
};

/// The window's model for v at nowUnix in text's words. enteringSerial: the customer chose
/// another serial from a problem or a trial, which shows the tabs.
ScreenModel screenModel(const View& v, std::int64_t nowUnix, const ScreenText& text,
                        const juce::String& product, bool enteringSerial);

/// A licence ID shortened for the screen, its start and end kept ("lic_01j…0000").
juce::String shortLicenceId(const juce::String& id);

/// "Licence <id>": a caption's spans, the ID monospaced and shortened.
std::vector<ScreenLabel::Span> licenceSpans(const juce::String& id, const ScreenText& text);

} // namespace afterglow::juce_adapter::detail
