/// @file Branding.h
/// The vendor's look on the activation screens: an accent, light or dark, or a full colour
/// scheme; a logo, what the trial includes, and the "Powered by Afterglow" line. Set on the
/// screens with ActivationComponent::setBranding(), or ActivationWindow::setBranding().
#pragma once

#include <memory>
#include <optional>

namespace afterglow::juce_adapter {

struct Branding {
    enum class Appearance { dark, light };

    /// Every colour the screens draw, for a plugin that brings its own scheme. Each one set is
    /// used as given, never moved for contrast: the plugin owns its contrast. Each one left
    /// empty comes from appearance and accent, as without a scheme.
    struct Colours {
        std::optional<juce::Colour> background; ///< The screens' and their window's background.
        std::optional<juce::Colour> surface;    ///< Buttons other than the main one.
        std::optional<juce::Colour> field;      ///< Text fields' background.
        std::optional<juce::Colour> text; ///< The headline, labels, fields' and buttons' text.
        /// Messages, details, hints, fields' placeholders and the "Powered by" words.
        std::optional<juce::Colour> mutedText;
        /// The main button, focus rings, the caret and selection, ticks, the drop outline.
        std::optional<juce::Colour> accent;
        /// Text on the accent. Without it, black or white, whichever reads on the accent.
        std::optional<juce::Colour> accentText;
        std::optional<juce::Colour> border;  ///< Fields' and tick boxes' outlines.
        std::optional<juce::Colour> error;   ///< A refusal's or failure's message.
        std::optional<juce::Colour> warning; ///< A notice: the licence changed.
        /// "Afterglow" in the Powered by line. Under the pointer it moves halfway to text.
        std::optional<juce::Colour> link;
    };

    /// The plugin's accent. The buttons' colours, their hover and pressed shades and the text
    /// on them are derived from it as the seller's checkout derives them, moved until they
    /// read on the screen's background; without one, the screens keep Afterglow's own.
    std::optional<juce::Colour> accent;
    /// The screens' theme.
    Appearance appearance = Appearance::dark;
    /// The plugin's own colours, over the theme's and the accent's.
    Colours colours;
    /// Shown left of the headline, at its height. The screens draw a copy.
    std::shared_ptr<const juce::Drawable> logo;
    /// What the trial includes, one short line each, in the plugin's language: shown under
    /// "Start trial" while a trial is offered.
    juce::StringArray trialIncludes;
    /// "Powered by Afterglow" at the foot of the screens, opposite Copy diagnostics, quiet
    /// beside the plugin's own words; "Afterglow" links to the website.
    bool poweredBy = true;
};

/// Where "Afterglow" in the Powered by line leads.
inline constexpr const char* kAfterglowSite = "https://afterglow.audio";

/// An accent's colours on one theme, each 0xFFRRGGBB.
struct AccentColours {
    std::uint32_t primary = 0;
    std::uint32_t primaryHover = 0;
    std::uint32_t primaryActive = 0;
    std::uint32_t onPrimary = 0; ///< Text on any of the three.
    bool adjusted = false;       ///< The accent was moved to read on the theme.
};

/// The accent's colours on the dark or the light theme: the same as checkout's for the
/// same accent, so the plugin and the seller's pages match.
AccentColours deriveAccent(juce::Colour accent, Branding::Appearance appearance);

/// The appearance's palette, with the accent's colours in place of Afterglow's when there is
/// one, and each colour of Branding::colours in place of its slot's.
skin::Palette brandedPalette(const Branding& branding);

/// The Powered by link's colours: at rest and under the pointer.
struct LinkColours {
    juce::Colour rest, hover;
};

/// The link's colours: Branding::colours.link, else the palette's muted text, brightening to
/// its text under the pointer.
LinkColours linkColours(const Branding& branding, const skin::Palette& palette);

} // namespace afterglow::juce_adapter
