/// @file GlassPaint.h
/// How the SDK's windows draw their light and their glass: solid fills, linear and radial
/// gradients and strokes, with no blur and no shadow. Internal to the windows and the skin.
#pragma once

#include "Theme.h"

namespace afterglow::juce_adapter::detail {

/// Whether a colour of the theme is still the one its glass was made for. One the plugin changed
/// is drawn as given, flat.
inline bool isGlass(juce::Colour colour, const ThemeGlass& glass) {
    return colour == glass.of && !glass.top.isTransparent();
}

/// A rounded box filled with colour as glass has it, or flat where the plugin changed it.
void fillGlass(juce::Graphics& g, juce::Rectangle<float> box, float radius, juce::Colour colour,
               const ThemeGlass& glass, float alpha = 1.0F);
/// A 1-pixel line inside a rounded box's edge, from top at its top to foot at part of its
/// height, and foot from there down.
void strokeRim(juce::Graphics& g, juce::Rectangle<float> box, float radius, juce::Colour top,
               juce::Colour foot, double part = 0.45);
/// A panel: its fill and its rim, or a flat fill with the divider as its outline.
void paintPanel(juce::Graphics& g, juce::Rectangle<float> box, float radius, const Theme& theme);

/// A circle of light in colour around centre, gone at radius, over what of area it reaches.
void paintGlow(juce::Graphics& g, juce::Rectangle<int> area, juce::Point<float> centre,
               float radius, juce::Colour colour, bool fallsFast = false);
/// The light over a window's background: tone's from behind the logo (the theme's own while
/// there is none) and the accent's from the top right corner.
void paintLight(juce::Graphics& g, juce::Rectangle<int> window, const Theme& theme,
                const Theme::Tone* tone);

} // namespace afterglow::juce_adapter::detail
