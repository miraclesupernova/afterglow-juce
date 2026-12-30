// ActivationComponent's painting: the logo and its badge, the body's cards, callouts and
// boxes, the drop overlay and the focus ring. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {
namespace {

float spinnerAngle() {
    if (prefersReducedMotion()) {
        return 0.0F; // still: a quarter arc that says "working" without moving
    }
    const auto turn = static_cast<float>(juce::Time::getMillisecondCounter() %
                                         static_cast<juce::uint32>(kSpinnerTurnMs)) /
                      static_cast<float>(kSpinnerTurnMs);
    return turn * juce::MathConstants<float>::twoPi;
}

const Theme::Tone& toneOf(const Theme& t, ScreenBadge::Tone tone) {
    switch (tone) {
    case ScreenBadge::Tone::Ok:
        return t.ok;
    case ScreenBadge::Tone::Info:
        return t.info;
    case ScreenBadge::Tone::Bad:
        return t.bad;
    case ScreenBadge::Tone::Warn:
    case ScreenBadge::Tone::Plain:
        break;
    }
    return t.warn;
}

void dashed(juce::Graphics& g, juce::Rectangle<float> r, float radius, float thickness,
            juce::Colour colour) {
    juce::Path outline, dashes;
    outline.addRoundedRectangle(r, radius);
    const float pattern[] = {6.0F, 4.0F};
    juce::PathStrokeType(thickness).createDashedStroke(dashes, outline, pattern, 2);
    g.setColour(colour);
    g.fillPath(dashes);
}

} // namespace

void ActivationComponent::paint(juce::Graphics& g) {
    const Theme& t = theme();
    g.fillAll(t.bg);
    paintLight(g, getLocalBounds(), t,
               model_.light == ScreenBadge::Tone::Plain ? nullptr : &toneOf(t, model_.light));
    if (branding_.paintBackground) {
        juce::Graphics::ScopedSaveState keep(g);
        branding_.paintBackground(g, getLocalBounds());
    }
    paintHeader(g);
    paintBody(g);
    paintButtonShadows(g, *this, theme());
    // The foot: a hairline over Copy diagnostics and the Powered by line.
    g.setColour(t.divider);
    g.fillRect(0, footTop_, getWidth(), 1);
    if (dropping_) {
        paintOverlay(g);
    }
}

void ActivationComponent::paintHeader(juce::Graphics& g) {
    const Theme& t = theme();
    const auto logo = logoArea_.toFloat();
    logo_.paint(g, logo, *skin_, branding_);
    const ScreenBadge& b = model_.badge;
    if (b.tone != ScreenBadge::Tone::Plain) { // decorative: the headline says the state
        paintBadge(g, logo, t, toneOf(t, b.tone).fg, b.icon,
                   b.spinner ? std::optional<float>(spinnerAngle()) : std::nullopt);
    }
}

void ActivationComponent::paintCallout(juce::Graphics& g, juce::Rectangle<int> area,
                                       const ScreenBadge::Tone tone, Icon icon) {
    // The icon beside its words' first line, wherever the layout put them.
    const auto& words = area == noticeBox_ ? notice_ : calloutText_;
    paintToneBox(g, area, theme(), toneOf(theme(), tone), icon, words.getY() - area.getY());
}

void ActivationComponent::paintBody(juce::Graphics& g) {
    const Theme& t = theme();
    if (!noticeBox_.isEmpty() && notice_.isVisible()) {
        paintCallout(g, noticeBox_, ScreenBadge::Tone::Info, Icon::Alert);
    }
    if (!card_.isEmpty()) {
        paintPanel(g, card_.toFloat(), t.radii.card, t);
    }
    if (!callout_.isEmpty()) {
        paintCallout(g, callout_, model_.callout.tone, model_.callout.icon);
    }
    if (!codeBox_.isEmpty()) {
        paintPanel(g, codeBox_.toFloat(), t.radii.card, t);
        const auto cap = codeCaption_.getBounds().toFloat();
        drawSpinner(g, juce::Rectangle<float>(cap.getX() - 21.0F, cap.getCentreY() - 7.0F, 14, 14),
                    t.text2, spinnerAngle());
    }
    if (!orLine_.isEmpty()) { // a hairline each side of "or"
        const auto words = or_.getBounds();
        const int y = orLine_.getCentreY();
        g.setColour(t.divider);
        g.fillRect(orLine_.getX(), y, words.getX() - 14 - orLine_.getX(), 1);
        g.fillRect(words.getRight() + 14, y, orLine_.getRight() - words.getRight() - 14, 1);
    }
    if (!dropZone_.isEmpty()) {
        dashed(g, dropZone_.toFloat().reduced(0.5F), t.radii.card, 1.5F, t.border);
        const auto words = dropHint_.getBounds().toFloat();
        drawIcon(g, Icon::FileUp, {words.getX() - 26.0F, words.getCentreY() - 8.5F, 17, 17},
                 t.text2);
    }
    int number = 1;
    for (const auto& step : {stepOne_, stepTwo_}) {
        if (step.isEmpty()) {
            continue;
        }
        const auto circle = step.toFloat();
        g.setColour(t.border);
        g.drawEllipse(circle.reduced(0.5F), 1.0F);
        g.setColour(t.text);
        g.setFont(skin_->uiFont(13.0F, 600));
        g.drawText(juce::String(number++), circle, juce::Justification::centred, false);
    }
    if (includes_.isVisible()) { // a tick before each line the trial includes
        const auto r = includes_.getBounds();
        for (const int top : tickTops_) {
            const auto tick = juce::Rectangle<float>(
                static_cast<float>(r.getX() - 24),
                static_cast<float>(r.getY() + top + (kTickPitch - 15) / 2), 15, 15);
            drawIcon(g, Icon::Check, tick, t.ok.fg, 2.4F);
        }
    }
    if (!messageIcon_.isEmpty()) { // an error's icon before its words
        drawIcon(g, Icon::Alert, messageIcon_.toFloat(), t.bad.fg, 1.9F);
    }
}

void ActivationComponent::paintOverlay(juce::Graphics& g) {
    const Theme& t = theme();
    const auto area = body_.expanded(8).toFloat();
    {
        juce::Graphics::ScopedSaveState keep(g);
        juce::Path shape;
        shape.addRoundedRectangle(area, t.radii.dropOverlay);
        g.reduceClipRegion(shape);
        g.setColour(t.accentBg);
        g.fillPath(shape);
        paintLight(g, getLocalBounds(), t, nullptr);
    }
    dashed(g, area.reduced(1.0F), t.radii.dropOverlay, 2.0F, t.accentText);
    const auto title = overlayTitle_.getBounds().toFloat();
    drawIcon(g, Icon::FileUp, {title.getCentreX() - 14.0F, title.getY() - 36.0F, 28, 28},
             t.accentText);
}

void ActivationComponent::paintOverChildren(juce::Graphics& g) {
    juce::Component* focused =
        previewFocus_ != nullptr ? previewFocus_ : juce::Component::getCurrentlyFocusedComponent();
    if (!skin_->focusVisible() || focused == nullptr || sheet_.isVisible() || focused == this ||
        !isParentOf(focused) || (previewFocus_ == nullptr && !focused->isShowing())) {
        return;
    }
    // The ring outside the control, a gap of the background between: never on a click.
    const auto r = getLocalArea(focused, focused->getLocalBounds()).toFloat();
    skin_->drawFocusRing(g, r, skin_->focusRadius(*focused), juce::Colours::transparentBlack);
}

} // namespace afterglow::juce_adapter
