// PoweredByLink: the screens' link to the website. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {

PoweredByLink::PoweredByLink() {
    setButtonText("Afterglow"); // a name: never translated
    setTooltip(kAfterglowSite);
    setFont(compat::font(kTextHeight), false);
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void PoweredByLink::setColours(juce::Colour rest, juce::Colour hover) {
    setColour(textColourId, rest);
    hover_ = hover;
    repaint();
}

int PoweredByLink::textWidth() const {
    return juce::roundToInt(
        std::ceil(compat::textWidth(compat::font(kTextHeight), getButtonText())));
}

void PoweredByLink::paintButton(juce::Graphics& g, bool highlighted, bool down) {
    const bool lit = highlighted || down || hasKeyboardFocus(false);
    g.setColour(lit ? hover_ : findColour(textColourId));
    g.setFont(compat::font(kTextHeight, lit ? juce::Font::underlined : juce::Font::plain));
    g.drawText(getButtonText(), getLocalBounds(), juce::Justification::centred, false);
}

} // namespace afterglow::juce_adapter
