// SkinLookAndFeel. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {

SkinLookAndFeel::SkinLookAndFeel(const skin::Palette& p) : palette_(p) {
    const auto c = [](std::uint32_t argb) { return juce::Colour(argb); };
    setColour(juce::ResizableWindow::backgroundColourId, c(p.bg));
    setColour(juce::Label::textColourId, c(p.text));
    setColour(juce::TextButton::buttonColourId, c(p.raised));
    setColour(juce::TextButton::buttonOnColourId, c(p.primary));
    setColour(juce::TextButton::textColourOffId, c(p.text));
    setColour(juce::TextButton::textColourOnId, c(p.onPrimary));
    setColour(juce::TextEditor::backgroundColourId, c(p.sunken));
    setColour(juce::TextEditor::textColourId, c(p.text));
    setColour(juce::TextEditor::outlineColourId, c(p.line));
    setColour(juce::TextEditor::focusedOutlineColourId, c(p.focus));
    setColour(juce::TextEditor::highlightColourId, c(p.accent).withAlpha(0.35F));
    setColour(juce::CaretComponent::caretColourId, c(p.accent));
    // The beta and news boxes: LookAndFeel_V4's own would keep its dark scheme on a light screen.
    setColour(juce::ToggleButton::textColourId, c(p.text));
    setColour(juce::ToggleButton::tickColourId, c(p.accent));
    setColour(juce::ToggleButton::tickDisabledColourId, c(p.line));
    setColour(juce::TooltipWindow::backgroundColourId, c(p.raised));
    setColour(juce::TooltipWindow::textColourId, c(p.text));
    setColour(juce::TooltipWindow::outlineColourId, c(p.line));
}

juce::Font SkinLookAndFeel::font(TextRole role) const {
    // Sizes in logical pixels, for the screens' fixed layout (ActivationComponent::resized).
    switch (role) {
    case TextRole::headline:
        return compat::font(18.0F, juce::Font::bold);
    case TextRole::code:
        return compat::font(28.0F, juce::Font::bold);
    }
    return compat::font(18.0F, juce::Font::bold);
}

void SkinLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& button,
                                           const juce::Colour& fill, bool highlighted, bool down) {
    const auto bounds = button.getLocalBounds().toFloat().reduced(1.0F);
    auto colour = button.isEnabled() ? fill : juce::Colour(palette_.raised).withAlpha(0.6F);
    if (button.isEnabled() && (highlighted || down)) {
        colour = colour.brighter(down ? 0.05F : 0.12F);
    }
    g.setColour(colour);
    g.fillRoundedRectangle(bounds, bounds.getHeight() / 2.0F); // pill
    if (button.hasKeyboardFocus(true)) {
        g.setColour(juce::Colour(palette_.focus));
        g.drawRoundedRectangle(bounds, bounds.getHeight() / 2.0F, 2.0F);
    }
}

void SkinLookAndFeel::fillTextEditorBackground(juce::Graphics& g, int width, int height,
                                               juce::TextEditor& editor) {
    g.setColour(editor.findColour(juce::TextEditor::backgroundColourId));
    g.fillRoundedRectangle(juce::Rectangle<int>(width, height).toFloat(), skin::kRadiusInput);
}

void SkinLookAndFeel::drawTextEditorOutline(juce::Graphics& g, int width, int height,
                                            juce::TextEditor& editor) {
    const bool focused = editor.hasKeyboardFocus(true) && !editor.isReadOnly();
    g.setColour(editor.findColour(focused ? juce::TextEditor::focusedOutlineColourId
                                          : juce::TextEditor::outlineColourId));
    g.drawRoundedRectangle(juce::Rectangle<int>(width, height).toFloat().reduced(0.5F),
                           skin::kRadiusInput, focused ? 2.0F : 1.0F);
}

} // namespace afterglow::juce_adapter
