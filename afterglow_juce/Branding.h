/// @file Branding.h
/// The plugin's look on the licence window: an accent, a theme, a background, a font and a
/// logo, from which every other colour is derived (Theme.h); the plugin's own colours and token
/// changes on top; what the trial includes; and the "Powered by Afterglow" line. Set on the
/// window with ActivationComponent::setBranding(), or ActivationWindow::setBranding(). For
/// anything beyond these, subclass SkinLookAndFeel.
#pragma once

#include "AfterglowSkin.h"

#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace afterglow::juce_adapter {

struct Theme;

struct Branding {
    enum class Appearance {
        dark,
        light,
        /// The computer's own setting (light or dark mode), read when the branding is set.
        system,
    };

    /// The face for one kind of text: a choice of one, not a juce::Typeface. typeface wins (one
    /// made from the plugin's own font data with juce::Typeface::createSystemTypefaceFor());
    /// else family names an installed font, whose medium and semibold styles the window uses
    /// where it has them; else the system's own (San Francisco on macOS, Segoe UI on Windows).
    struct FontFace {
        juce::Typeface::Ptr typeface;
        juce::String family;
        bool isSet() const { return typeface != nullptr || family.isNotEmpty(); }
    };
    /// The window's typefaces; the sizes stay the window's own. A role left unset takes body's.
    /// Serials, licence IDs and the sign-in code stay in the system's monospaced face.
    struct Fonts {
        FontFace headline; ///< The headline, section and sheet titles.
        FontFace body;     ///< Everything else: give this one to change the window's font.
        FontFace buttons;  ///< The buttons' words.
    };

    /// Colours used as given, never moved for contrast: the plugin owns their contrast
    /// (contrastIssues() checks it). Each one left empty comes from the theme. For changes
    /// beyond these, adjustTheme reaches every token.
    struct Colours {
        /// The window's background. Without Branding::background, the surfaces are derived
        /// from it as from that, and its lightness picks the appearance as that one's does.
        std::optional<juce::Colour> background;
        std::optional<juce::Colour> surface; ///< Secondary buttons.
        std::optional<juce::Colour> field;   ///< Text fields' background.
        std::optional<juce::Colour> text;    ///< The headline, labels, fields' and buttons' text.
        /// Captions, hints, the eyebrow, fields' placeholders and the "Powered by" words.
        std::optional<juce::Colour> mutedText;
        /// The accent, as Branding::accent (which it wins over).
        std::optional<juce::Colour> accent;
        /// Text on the accent. Without it, white or near black, whichever reads on the accent.
        std::optional<juce::Colour> accentText;
        std::optional<juce::Colour> border;  ///< Fields', buttons' and tick boxes' outlines.
        std::optional<juce::Colour> error;   ///< A refusal's or failure's words and outlines.
        std::optional<juce::Colour> warning; ///< The warning tone.
        /// "Afterglow" in the Powered by line.
        std::optional<juce::Colour> link;
    };

    /// The plugin's accent, one colour: the primary button, links, the focus ring and ticks
    /// are derived from it, each moved until it reads on the window. Without one,
    /// the window is neutral graphite.
    std::optional<juce::Colour> accent;
    /// The window's theme, unless there is a background (below, or Colours::background): its
    /// lightness then decides, so the words always read on it.
    Appearance appearance = Appearance::dark;
    /// The plugin's own colours, over the theme's.
    Colours colours;
    /// The plugin's logo: square, drawn 44 by 44 with rounded corners at the window's top left.
    /// The window draws a copy, at any scale: an SVG (juce::Drawable::createFromImageData)
    /// stays sharp on every display. Without one: the logo the build embedded with CMake's
    /// afterglow_juce_licence_logo(), else the plugin's own icon (JUCE's ICON_BIG or
    /// ICON_SMALL), else the product name's first letter on a tile in the accent (Logo.h).
    std::shared_ptr<const juce::Drawable> logo;
    /// What the trial includes, one to three short lines, in the plugin's language: ticked
    /// under "Free trial".
    juce::StringArray trialIncludes;
    /// "Powered by Afterglow" at the foot of the window, opposite Copy diagnostics, quiet
    /// beside the plugin's own words; "Afterglow" links to the website.
    bool poweredBy = true;

    // From SDK 0.10.0.

    /// The window's background, from which its surfaces, lines and secondary words are
    /// derived at the theme's lightness offsets, in its hue. Empty: the theme's graphite. Its
    /// lightness picks the appearance (appearanceOn() in Theme.h): a light background gets
    /// dark words whatever Branding::appearance says, a dark one light words.
    std::optional<juce::Colour> background;
    /// The window's typefaces.
    Fonts fonts;
    /// Paints the window's background, after the background colour fills it and before
    /// anything else: a texture, a gradient, hairlines. Called on the message thread with the
    /// window's bounds; keep it quick, and keep the words readable on it.
    std::function<void(juce::Graphics&, juce::Rectangle<int>)> paintBackground;
    /// Changes any token after the theme is derived and the colours above are applied: a
    /// radius, a status colour, a shadow, a spacing. Called each time the branding is set.
    std::function<void(Theme&)> adjustTheme;
    /// The product's name in the eyebrow over the headline ("Meridian · version 1.3.2").
    /// Empty: the plugin build's own (JucePlugin_Name), if it has one.
    juce::String productName;
    /// The version in the eyebrow. Empty: the plugin build's own (JucePlugin_VersionString).
    juce::String productVersion;
};

/// Where "Afterglow" in the Powered by line leads.
inline constexpr const char* kAfterglowSite = "https://afterglow.audio";

/// dark or light: system resolved to the computer's setting now.
Branding::Appearance resolvedAppearance(Branding::Appearance appearance);

/// An accent's colours on one theme, each 0xFFRRGGBB.
struct AccentColours {
    std::uint32_t primary = 0;
    std::uint32_t primaryHover = 0;
    std::uint32_t primaryActive = 0;
    std::uint32_t onPrimary = 0; ///< Text on any of the three.
    bool adjusted = false;       ///< The accent was moved to read on the theme.
};

/// The accent's colours on the dark or the light theme as the seller's checkout derives them,
/// for a plugin's own pages that match it. The licence window derives its own (Theme.h).
AccentColours deriveAccent(juce::Colour accent, Branding::Appearance appearance);

/// The branding's theme (themeFor()) in the slots of a skin palette, for code written against
/// SDK 0.9.1's palette. New code reads the Theme.
skin::Palette brandedPalette(const Branding& branding);

/// The Powered by link's colours: at rest and under the pointer.
struct LinkColours {
    juce::Colour rest, hover;
};

/// The link's colours: the theme's link colour, moving toward the text under the pointer.
LinkColours linkColours(const Branding& branding, const skin::Palette& palette);

/// The contrast ratio of two colours, 1 to 21, as WCAG 2.2 defines it (alpha ignored).
double contrastRatio(juce::Colour a, juce::Colour b);

/// A pair of colours in the window that reads less well than WCAG 2.2 AA asks.
struct ContrastIssue {
    juce::String what; ///< Which words or part, on what: "text-2 on bg".
    juce::Colour foreground, background;
    double ratio = 0;  ///< What they give.
    double needed = 0; ///< 4.5 for text, 3 for the parts of a control.
};

/// themeIssues(themeFor(branding)): where the branding's colours, as the window draws them,
/// read less well than WCAG 2.2 AA asks. Empty when all pass. The window never moves a
/// plugin's own colours for contrast; a debug build logs these when the branding is set. Call
/// it in the plugin's tests to keep its scheme readable.
std::vector<ContrastIssue> contrastIssues(const Branding& branding);

} // namespace afterglow::juce_adapter
