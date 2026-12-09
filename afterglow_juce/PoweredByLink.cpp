// PoweredByLink: the screens' link to the website. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {

PoweredByLink::PoweredByLink() {
    setButtonText("Afterglow"); // a name: never translated
    setTooltip(kAfterglowSite);
    setFont(base_, false);
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void PoweredByLink::setColours(juce::Colour rest, juce::Colour hover) {
    setColour(textColourId, rest);
    hover_ = hover;
    repaint();
}

void PoweredByLink::setBaseFont(const juce::Font& baseFont) {
    base_ = baseFont;
    setFont(base_, false);
    repaint();
}

int PoweredByLink::textWidth() const {
    return juce::roundToInt(std::ceil(compat::textWidth(base_, getButtonText())));
}

void PoweredByLink::paintButton(juce::Graphics& g, bool highlighted, bool down) {
    const bool lit = highlighted || down || hasKeyboardFocus(false);
    g.setColour(lit ? hover_ : findColour(textColourId));
    g.setFont(base_);
    g.drawText(getButtonText(), getLocalBounds(), juce::Justification::centred, false);
    // Under the words, clear of the descenders: dotted at rest, so it reads as a link; solid
    // under the pointer.
    const float w = static_cast<float>(textWidth());
    const float x = (static_cast<float>(getWidth()) - w) / 2.0F;
    const float y = std::floor((static_cast<float>(getHeight()) + base_.getHeight()) / 2.0F) + 1.0F;
    if (lit) {
        g.fillRect(x, y, w, 1.0F);
        return;
    }
    for (float dot = x; dot < x + w; dot += 3.0F) {
        g.fillRect(dot, y, 1.5F, 1.0F);
    }
}

} // namespace afterglow::juce_adapter
