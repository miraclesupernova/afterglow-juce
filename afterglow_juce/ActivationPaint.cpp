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

void box(juce::Graphics& g, juce::Rectangle<int> r, juce::Colour fill, juce::Colour edge,
         float radius) {
    const auto f = r.toFloat();
    g.setColour(fill);
    g.fillRoundedRectangle(f, radius);
    g.setColour(edge);
    g.drawRoundedRectangle(f.reduced(0.5F), radius - 0.5F, 1.0F);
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
    paintShadows(g);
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
    paintLogo(g, logo);
    g.setColour(juce::Colour::fromFloatRGBA(0.5F, 0.5F, 0.5F, 0.18F)); // a hairline inside
    g.drawRoundedRectangle(logo.reduced(0.5F), t.radii.logo - 0.5F, 1.0F);
    const ScreenBadge& b = model_.badge;
    if (b.tone == ScreenBadge::Tone::none) {
        return;
    }
    // The badge: decorative (the headline says the state), at the logo's bottom right.
    const float size = static_cast<float>(t.controls.badge);
    const auto badge = juce::Rectangle<float>(logo.getRight() - size + 5.0F,
                                              logo.getBottom() - size + 5.0F, size, size);
    g.setColour(t.bg);
    g.fillEllipse(badge.expanded(2.0F));
    g.setColour(toneOf(t, b.tone).fg);
    g.fillEllipse(badge);
    const auto inner = badge.withSizeKeepingCentre(12.0F, 12.0F);
    if (b.spinner) {
        drawSpinner(g, inner, t.bg, spinnerAngle());
    } else {
        drawIcon(g, b.icon, inner, t.bg, 3.0F);
    }
}

void ActivationComponent::paintLogo(juce::Graphics& g, juce::Rectangle<float> tile) {
    const Theme& t = theme();
    // The icon's pixels for the tile's: 44 on a standard display, 88 on a Retina one.
    const int px = juce::roundToInt(
        std::ceil(tile.getWidth() * g.getInternalContext().getPhysicalPixelScaleFactor()));
    if (logo_.px != px || logo_.tile != tile) {
        layOutLogo(tile, px);
    }
    const LogoChoice& logo = logo_.logo;
    juce::Graphics::ScopedSaveState keep(g);
    juce::Path clip;
    clip.addRoundedRectangle(tile, t.radii.logo);
    g.reduceClipRegion(clip);
    if (logo.drawable != nullptr) {
        logo.drawable->drawWithin(g, tile, juce::RectanglePlacement::centred, 1.0F);
        return;
    }
    if (logo.icon.isValid()) {
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        g.drawImage(logo.icon, tile, juce::RectanglePlacement::centred);
        return;
    }
    g.setColour(t.logoBg);
    g.fillRect(tile);
    if (logo.letter.isEmpty()) { // no name to show: a waveform
        drawIcon(g, Icon::wave, tile.withSizeKeepingCentre(22.0F, 22.0F), t.logoFg, 2.0F);
        return;
    }
    g.setColour(t.logoFg);
    logo_.letter.draw(g);
}

void ActivationComponent::layOutLogo(juce::Rectangle<float> tile, int px) {
    ++logoTileLayouts;
    logo_.px = px;
    logo_.tile = tile;
    logo_.letter.clear();
    logo_.logo = chooseLogo(
        branding_.logo, buildLogo_,
        [this, px] {
            if (px != iconPx_) {
                icon_ = pluginIcon(px);
                iconPx_ = px;
            }
            return icon_;
        },
        productName());
    const juce::String& letter = logo_.logo.letter;
    if (letter.isEmpty()) {
        return;
    }
    // Sized by its capitals' height, 36% of the tile's (a 22-pixel letter in 44), whatever the
    // typeface's proportions, and centred on that height rather than the line box, so the letter
    // sits in the middle.
    const juce::Font base = skin_->font(TextRole::headline).withHeight(tile.getHeight() / 2.0F);
    const auto inkOf = [](const juce::Font& f, const juce::String& s) { // the outline's bounds
        juce::GlyphArrangement a;
        a.addLineOfText(f, s, 0.0F, 0.0F);
        juce::Path outline;
        a.createPath(outline);
        return outline.getBounds();
    };
    const float capHeight = inkOf(base, "H").getHeight();
    const juce::Font font =
        capHeight > 0.0F ? base.withHeight(base.getHeight() * tile.getHeight() * 0.36F / capHeight)
                         : base;
    const auto caps = inkOf(font, "H");
    const auto ink = inkOf(font, letter);
    logo_.letter.addLineOfText(font, letter, tile.getCentreX() - ink.getCentreX(),
                               tile.getCentreY() - caps.getCentreY());
}

void ActivationComponent::paintCallout(juce::Graphics& g, juce::Rectangle<int> area,
                                       const ScreenBadge::Tone tone, Icon icon) {
    const Theme& t = theme();
    const Theme::Tone& c = toneOf(t, tone);
    box(g, area, c.bg, c.line, t.radii.card);
    const auto iconBox = juce::Rectangle<float>(static_cast<float>(area.getX() + 15),
                                                static_cast<float>(area.getY() + 13 + 2), 16, 16);
    drawIcon(g, icon, iconBox, c.fg, 2.0F);
}

void ActivationComponent::paintBody(juce::Graphics& g) {
    const Theme& t = theme();
    if (!noticeBox_.isEmpty() && notice_.isVisible()) {
        paintCallout(g, noticeBox_, ScreenBadge::Tone::info, Icon::alert);
    }
    if (!card_.isEmpty()) {
        box(g, card_, t.surface, t.divider, t.radii.card);
    }
    if (!callout_.isEmpty()) {
        paintCallout(g, callout_, model_.callout.tone, model_.callout.icon);
    }
    if (!codeBox_.isEmpty()) {
        box(g, codeBox_, t.sunken, t.divider, t.radii.card);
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

/// Primary buttons and raised segments sit on a soft shadow.
void ActivationComponent::paintShadows(juce::Graphics& g) {
    const Theme& t = theme();
    for (auto* c : getChildren()) {
        auto* b = dynamic_cast<juce::TextButton*>(c);
        if (b == nullptr || !b->isVisible() || !b->isEnabled() ||
            buttonRole(*b) == ButtonRole::link) {
            continue;
        }
        juce::Path p;
        p.addRoundedRectangle(b->getBounds().toFloat(), t.radii.control);
        juce::DropShadow(t.buttonShadow.colour, t.buttonShadow.radius, t.buttonShadow.offset)
            .drawForPath(g, p);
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
