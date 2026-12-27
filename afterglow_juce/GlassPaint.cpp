// The windows' light and glass. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter::detail {

void paintGlow(juce::Graphics& g, juce::Rectangle<int> area, juce::Point<float> centre,
               float radius, juce::Colour colour, bool fallsFast) {
    if (colour.isTransparent()) {
        return;
    }
    juce::ColourGradient light(colour, centre, colour.withAlpha(0.0F), centre.translated(radius, 0),
                               true);
    if (fallsFast) { // most of it near its source
        light.addColour(0.55, colour.withMultipliedAlpha(0.36F));
    }
    g.setGradientFill(light);
    g.fillRect(area);
}

void fillGlass(juce::Graphics& g, juce::Rectangle<float> box, float radius, juce::Colour colour,
               const ThemeGlass& glass, float alpha) {
    if (isGlass(colour, glass)) {
        g.setGradientFill(juce::ColourGradient::vertical(
            glass.top.withMultipliedAlpha(alpha), glass.bottom.withMultipliedAlpha(alpha), box));
    } else {
        g.setColour(colour.withMultipliedAlpha(alpha));
    }
    g.fillRoundedRectangle(box, radius);
}

void strokeRim(juce::Graphics& g, juce::Rectangle<float> box, float radius, juce::Colour top,
               juce::Colour foot, double part) {
    if (top == foot) {
        g.setColour(top);
    } else {
        auto rim = juce::ColourGradient::vertical(top, foot, box);
        rim.addColour(part, foot);
        g.setGradientFill(rim);
    }
    g.drawRoundedRectangle(box.reduced(0.5F), std::max(0.0F, radius - 0.5F), 1.0F);
}

void paintPanel(juce::Graphics& g, juce::Rectangle<float> box, float radius, const Theme& t) {
    fillGlass(g, box, radius, t.surface, t.surfaceGlass);
    if (isGlass(t.surface, t.surfaceGlass)) {
        strokeRim(g, box, radius, t.surfaceGlass.rimTop, t.surfaceGlass.rimBottom);
    } else {
        strokeRim(g, box, radius, t.divider, t.divider);
    }
}

void paintLight(juce::Graphics& g, juce::Rectangle<int> window, const Theme& t,
                const Theme::Tone* tone) {
    const juce::Colour logo = tone != nullptr ? tone->light : t.light;
    const juce::Colour corner = t.cornerLight.value_or(logo.withMultipliedAlpha(0.5F));
    const auto area = window.toFloat();
    paintGlow(g, window, area.getTopRight(), 420.0F, corner, false);
    paintGlow(g, window, area.getTopLeft().translated(46.0F, 50.0F), 400.0F, logo, true);
}

} // namespace afterglow::juce_adapter::detail
