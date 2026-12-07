/// @file Branding.h
/// The vendor's look on the activation screens: an accent, light or dark, a logo, what the
/// trial includes, and the "Powered by Afterglow" line. Set on the screens with
/// ActivationComponent::setBranding().
#pragma once

#include <memory>
#include <optional>

namespace afterglow::juce_adapter {

struct Branding {
    enum class Appearance { dark, light };

    /// The plugin's accent. The buttons' colours, their hover and pressed shades and the text
    /// on them are derived from it as the seller's checkout derives them, moved until they
    /// read on the screen's background; without one, the screens keep Afterglow's own.
    std::optional<juce::Colour> accent;
    /// The screens' theme.
    Appearance appearance = Appearance::dark;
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
/// one.
skin::Palette brandedPalette(const Branding& branding);

} // namespace afterglow::juce_adapter
