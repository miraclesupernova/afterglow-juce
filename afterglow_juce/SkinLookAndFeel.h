/// @file SkinLookAndFeel.h
/// The Accretion design for the activation screens (AfterglowSkin.h, generated from the
/// frontend's tokens.json): the palette, pill buttons and rounded fields. ActivationComponent
/// uses it unless the plugin gives the component its own LookAndFeel.
#pragma once

#include "AfterglowSkin.h"

namespace afterglow::juce_adapter {

/// What a piece of text is on the screens, so the skin, not each screen, picks its type.
enum class TextRole {
    headline, ///< The screen's title: what the licence is.
    code,     ///< The sign-in code, read against the approval page.
};

/// Colours, shapes and type from one skin palette.
class SkinLookAndFeel : public juce::LookAndFeel_V4 {
  public:
    explicit SkinLookAndFeel(const skin::Palette& palette = skin::kDark);

    /// The palette in use, for components that paint themselves.
    const skin::Palette& palette() const noexcept { return palette_; }

    /// The font for a role, on every JUCE version the module supports (JuceCompat.h).
    [[nodiscard]] juce::Font font(TextRole role) const;

    void drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour& fill,
                              bool highlighted, bool down) override;
    void fillTextEditorBackground(juce::Graphics& g, int width, int height,
                                  juce::TextEditor& editor) override;
    void drawTextEditorOutline(juce::Graphics& g, int width, int height,
                               juce::TextEditor& editor) override;

  private:
    skin::Palette palette_;
};

} // namespace afterglow::juce_adapter
