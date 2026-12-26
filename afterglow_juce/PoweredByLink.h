/// @file PoweredByLink.h
/// The link in the activation screens' "Powered by Afterglow" line (Branding::poweredBy).
#pragma once

namespace afterglow::juce_adapter {

/// The link in the screens' "Powered by Afterglow" line: quiet at rest, brighter and
/// underlined under the pointer, on either theme. JUCE's own link darkens instead, which on a
/// dark screen would dim it.
class PoweredByLink final : public juce::HyperlinkButton {
  public:
    static constexpr float kTextHeight = 13.0F;

    PoweredByLink();
    /// The colours at rest and under the pointer.
    void setColours(juce::Colour rest, juce::Colour hover);
    /// Its font, kTextHeight tall in the screens' body typeface: a dotted underline at rest,
    /// solid when lit.
    void setBaseFont(const juce::Font& baseFont);
    /// The width of its word, with nothing around it.
    int textWidth() const;
    void paintButton(juce::Graphics& g, bool highlighted, bool down) override;

  private:
    juce::Colour hover_;
    juce::Font base_ = detail::compat::font(kTextHeight);
};

} // namespace afterglow::juce_adapter
