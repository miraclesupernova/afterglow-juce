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
    case ScreenBadge::Tone::ok:
        return t.ok;
    case ScreenBadge::Tone::info:
        return t.info;
    case ScreenBadge::Tone::bad:
        return t.bad;
    case ScreenBadge::Tone::warn:
    case ScreenBadge::Tone::none:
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
    if (b.tone != ScreenBadge::Tone::none) { // decorative: the headline says the state
        paintBadge(g, logo, t, toneOf(t, b.tone).fg, b.icon,
                   b.spinner ? std::optional<float>(spinnerAngle()) : std::nullopt);
    }
}

void ActivationComponent::paintCallout(juce::Graphics& g, juce::Rectangle<int> area,
                                       const ScreenBadge::Tone tone, Icon icon) {
    paintToneBox(g, area, theme(), toneOf(theme(), tone), icon);
}

void ActivationComponent::paintBody(juce::Graphics& g) {
    const Theme& t = theme();
    if (!noticeBox_.isEmpty() && notice_.isVisible()) {
        paintCallout(g, noticeBox_, ScreenBadge::Tone::info, Icon::alert);
    }
    if (!card_.isEmpty()) {
        paintBox(g, card_, t.surface, t.divider, t.radii.card);
    }
    if (!callout_.isEmpty()) {
        paintCallout(g, callout_, model_.callout.tone, model_.callout.icon);
    }
    if (!codeBox_.isEmpty()) {
        paintBox(g, codeBox_, t.sunken, t.divider, t.radii.card);
        const auto cap = codeCaption_.getBounds().toFloat();
        drawSpinner(g, juce::Rectangle<float>(cap.getX() - 18.0F, cap.getCentreY() - 6.0F, 12, 12),
                    t.text2, spinnerAngle());
    }
    if (!orLine_.isEmpty()) { // a hairline each side of "or"
        const auto words = or_.getBounds();
        const int y = orLine_.getCentreY();
        g.setColour(t.divider);
        g.fillRect(orLine_.getX(), y, words.getX() - 10 - orLine_.getX(), 1);
        g.fillRect(words.getRight() + 10, y, orLine_.getRight() - words.getRight() - 10, 1);
    }
    if (!dropZone_.isEmpty()) {
        dashed(g, dropZone_.toFloat().reduced(0.5F), t.radii.card, 1.0F, t.border);
        const auto words = dropHint_.getBounds().toFloat();
        drawIcon(g, Icon::fileUp, {words.getX() - 24.0F, words.getCentreY() - 8.0F, 16, 16},
                 t.text2);
    }
    int number = 1;
    for (const auto& step : {stepOne_, stepTwo_}) {
        if (step.isEmpty()) {
            continue;
        }
        const auto circle = step.withSize(20, 20).toFloat();
        g.setColour(t.sunken);
        g.fillEllipse(circle);
        g.setColour(t.divider);
        g.drawEllipse(circle.reduced(0.5F), 1.0F);
        g.setColour(t.text2);
        g.setFont(skin_->uiFont(11.0F, 600));
        g.drawText(juce::String(number++), circle, juce::Justification::centred, false);
    }
    if (includes_.isVisible()) { // a tick before each line the trial includes
        const auto r = includes_.getBounds();
        for (const int top : tickTops_) {
            const auto tick = juce::Rectangle<float>(
                static_cast<float>(r.getX() - 22), static_cast<float>(r.getY() + top + 3), 14, 14);
            drawIcon(g, Icon::check, tick, t.ok.fg, 2.25F);
        }
    }
    if (!messageIcon_.isEmpty()) { // an error's icon before its words
        drawIcon(g, Icon::alert, messageIcon_.toFloat(), t.bad.fg);
    }
}

void ActivationComponent::paintOverlay(juce::Graphics& g) {
    const Theme& t = theme();
    const auto area = body_.expanded(8).toFloat();
    g.setColour(t.accentBg);
    g.fillRoundedRectangle(area, t.radii.dropOverlay);
    dashed(g, area.reduced(1.0F), t.radii.dropOverlay, 2.0F, t.accentText);
    const auto title = overlayTitle_.getBounds().toFloat();
    drawIcon(g, Icon::fileUp, {title.getCentreX() - 14.0F, title.getY() - 36.0F, 28, 28},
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
    skin_->drawFocusRing(g, r, skin_->focusRadius(*focused), theme().bg);
}

} // namespace afterglow::juce_adapter
