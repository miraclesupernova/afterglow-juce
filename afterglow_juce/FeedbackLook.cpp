// FeedbackComponent's words, look, layout and painting. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {

juce::String FeedbackComponent::productName() const {
    const juce::String name = productNameOf(branding_);
    return name.isNotEmpty() ? name : text()(Msg::ProductUnnamed);
}

juce::String FeedbackComponent::details() const {
    const DeviceDetails& from = outbox_.from();
    juce::StringArray parts;
    parts.add((productName() + " " + juce::String::fromUTF8(from.pluginVersion.c_str())).trim());
    for (const std::string* s : {&from.format, &from.host, &from.os}) {
        parts.add(juce::String::fromUTF8(s->c_str()));
    }
    parts.removeEmptyStrings();
    return parts.joinIntoString(juce::String::fromUTF8(" \xC2\xB7 "));
}

juce::String FeedbackComponent::problemWords() const {
    using Problem = FeedbackOutbox::Problem;
    const ScreenText& t = text();
    switch (outbox_.problem()) {
    case Problem::NoProblem:
        return {};
    case Problem::Unreachable:
        return t(Msg::FeedbackUnreachable);
    case Problem::TooMany:
        return t(Msg::FeedbackTooMany);
    case Problem::Unavailable:
        return t(Msg::FeedbackUnavailable);
    case Problem::BadEmail:
        return t(Msg::FeedbackBadEmail);
    case Problem::BadMessage:
        return t(Msg::FeedbackBadMessage);
    }
    return {};
}

void FeedbackComponent::setText(std::shared_ptr<const ScreenText> words) {
    text_ = std::move(words);
    applyText();
    styleFields(); // the typeface follows the language
    refresh();
}

void FeedbackComponent::applyText() {
    const ScreenText& t = text();
    skin_->setJapanese(t.japanese());
    setTitle(t(Msg::FeedbackWindowTitle, {{"product", productName()}}));
    kinds_.setSegments({t(Msg::FeedbackBug), t(Msg::FeedbackIdea)});
    kinds_.setTitle(t(Msg::FeedbackKinds));
    message_.setTitle(t(Msg::FeedbackMessage));
    email_.setTitle(t(Msg::FeedbackEmail));
    email_.setHint(t(Msg::FeedbackEmail));
    done_.setButtonText(t(Msg::FeedbackDone));
    another_.setButtonText(t(Msg::FeedbackAnother));
    poweredBy_.setText(t);
}

void FeedbackComponent::setBranding(Branding branding) {
    branding_ = std::move(branding);
    logo_.reset();
    auto fresh = std::make_unique<SkinLookAndFeel>(branding_);
    fresh->setFocusVisible(skin_->focusVisible());
    fresh->setJapanese(text().japanese());
    fresh->setCompact(skin_->compact());
    if (&getLookAndFeel() == skin_.get()) { // not one the plugin set
        setLookAndFeel(fresh.get());
    }
    skin_ = std::move(fresh);
    poweredBy_.setVisible(branding_.poweredBy);
    styleFields();
    applyText();
    refresh();
}

void FeedbackComponent::applyColours() {
    const Theme& t = theme();
    const auto colour = [](juce::Label& l, juce::Colour c) {
        l.setColour(juce::Label::textColourId, c);
    };
    for (auto* l : {&headline_, &problem_, &thanks_}) {
        colour(*l, t.text);
    }
    for (auto* l : {&eyebrow_, &note_, &thanksNote_}) {
        colour(*l, t.text2);
    }
    const bool over = outbox_.messageLength() > FeedbackOutbox::kMaxMessage;
    colour(count_, over ? t.bad.fg : t.text2);
    colour(emailNote_, outbox_.problem() == FeedbackOutbox::Problem::BadEmail ? t.bad.fg : t.text2);
    instead_.setColour(juce::TextButton::textColourOffId, t.text);
    poweredBy_.applyColours(*skin_);
}

/// The fields' type and colours: once for a branding, never on a refresh, which would move the
/// text under the caret.
void FeedbackComponent::styleFields() {
    const Theme& t = theme();
    const auto font = skin_->font(TextRole::Body);
    for (auto* e : {&message_, &email_}) {
        e->setFont(font);
        e->setBorder({});
        e->setColour(juce::TextEditor::textColourId, t.text);
        e->setColour(juce::TextEditor::backgroundColourId, t.field);
        e->applyFontToAllText(font);
        e->applyColourToAllText(t.text);
    }
    message_.setIndents(t.controls.fieldPadX, 9);
    message_.setLineSpacing(std::max(
        1.0F, static_cast<float>(SkinLookAndFeel::lineHeight(TextRole::Body)) / font.getHeight()));
    email_.setIndents(t.controls.fieldPadX, 0);
    email_.setJustification(juce::Justification::centredLeft);
}

void FeedbackComponent::resized() {
    ScreenFrame f =
        screenFrame(theme(), getWidth(), getHeight(), ActivationComponent::kMaxColumnWidth);
    if (skin_->setCompact(f.compact)) { // the type follows the size
        styleFields();
        applyColours();
    }
    logoArea_ = placeHeader(f, getWidth(), eyebrow_, headline_);
    footTop_ = getHeight() - f.footer;
    if (branding_.poweredBy) {
        const int link = theme().controls.smallButtonHeight;
        poweredBy_.place(getWidth() - (f.pad - 4), footTop_ + (f.footer - link) / 2, link);
    } else { // no foot: its room is the form's
        f.body.setBottom(getHeight() - f.pad);
    }
    problemBox_ = {};
    ring_ = {};
    if (thanking()) {
        layOutThanks(f);
    } else {
        layOutForm(f);
    }
}

/// From the bottom up: the message takes what the rest leaves.
void FeedbackComponent::layOutForm(const ScreenFrame& f) {
    const Theme::Controls& c = theme().controls;
    const int x = f.body.getX();
    const int w = f.body.getWidth();
    int bottom = f.body.getBottom();

    // As wide as its longest words with the spinner, so that it doesn't jump as it sends.
    int sendW = send_.getBestWidthForHeight(c.buttonHeight);
    for (const Msg m :
         {Msg::FeedbackSend, Msg::FeedbackSending, Msg::FeedbackRetrying, Msg::FeedbackTryAgain}) {
        const float words = compat::textWidth(skin_->buttonFont(send_), text()(m));
        sendW = std::max(sendW, juce::roundToInt(std::ceil(words)) + c.icon + c.iconGap +
                                    2 * c.buttonPadX + 2);
    }
    const int noteW = w - sendW - 16;
    const int noteH = note_.heightFor(noteW);
    const int rowH = std::max(c.buttonHeight, noteH);
    send_.setBounds(x + w - sendW, bottom - rowH + (rowH - c.buttonHeight) / 2, sendW,
                    c.buttonHeight);
    note_.setBounds(x, bottom - rowH + (rowH - noteH) / 2, noteW, noteH);
    bottom -= rowH + f.row;

    if (problem_.isVisible()) {
        const int inner = w - kNoticeWordsX - kNoticePadX;
        const int h = problem_.heightFor(inner);
        const int link = instead_.isVisible() ? c.smallButtonHeight : 0;
        problemBox_ = {x, bottom - (13 + h + (link > 0 ? link + 5 : 13)), w,
                       13 + h + (link > 0 ? link + 5 : 13)};
        problem_.setBounds(x + kNoticeWordsX, problemBox_.getY() + 13, inner, h);
        instead_.setBounds(x + kNoticeWordsX, problem_.getBottom(),
                           std::min(inner, instead_.getBestWidthForHeight(link)), link);
        bottom = problemBox_.getY() - f.row;
    }

    const int emailW = w * 3 / 5;
    const int whyW = w - emailW - 12;
    const int whyH = emailNote_.heightFor(whyW);
    const int emailH = std::max(c.fieldHeight, whyH);
    email_.setBounds(x, bottom - emailH + (emailH - c.fieldHeight) / 2, emailW, c.fieldHeight);
    emailNote_.setBounds(x + emailW + 12, bottom - emailH + (emailH - whyH) / 2, whyW, whyH);
    bottom -= emailH + f.row;

    kinds_.setBounds(x, f.body.getY(), w, f.tabs);
    if (count_.isVisible()) {
        const int line = skin_->linePitch(TextRole::Caption);
        count_.setBounds(x, bottom - line, w, line);
        bottom -= line + 4;
    }
    const int top = kinds_.getBottom() + f.row;
    message_.setBounds(x, top, w, std::max(c.fieldHeight, bottom - top));
}

void FeedbackComponent::layOutThanks(const ScreenFrame& f) {
    const int h = theme().controls.buttonHeight;
    const int d = 72;
    const int w = std::min(f.body.getWidth(), 360);
    const int titleH = thanks_.heightFor(w);
    const int noteH = thanksNote_.heightFor(w);
    const int total = d + f.section + titleH + 6 + noteH + f.section + 4 + h;
    const int x = f.body.getCentreX() - w / 2;
    int y = f.body.getY() + std::max(0, (f.body.getHeight() - total) / 2);
    ring_ = {f.body.getCentreX() - d / 2, y, d, d};
    y += d + f.section;
    thanks_.setBounds(x, y, w, titleH);
    y += titleH + 6;
    thanksNote_.setBounds(x, y, w, noteH);
    y += noteH + f.section + 4;
    const int doneW = done_.isVisible() ? done_.getBestWidthForHeight(h) : 0;
    const int anotherW = another_.getBestWidthForHeight(h);
    const int gap = doneW > 0 ? 8 : 0;
    const int left = f.body.getCentreX() - (anotherW + gap + doneW) / 2;
    another_.setBounds(left, y, anotherW, h);
    done_.setBounds(left + anotherW + gap, y, doneW, h);
}

void FeedbackComponent::paint(juce::Graphics& g) {
    using Problem = FeedbackOutbox::Problem;
    const Theme& t = theme();
    g.fillAll(t.bg);
    const Theme::Tone* light = thanking()                                ? &t.ok
                               : outbox_.problem() != Problem::NoProblem ? &t.warn
                                                                         : nullptr;
    paintLight(g, getLocalBounds(), t, light);
    if (branding_.paintBackground) {
        juce::Graphics::ScopedSaveState keep(g);
        branding_.paintBackground(g, getLocalBounds());
    }
    const auto tile = logoArea_.toFloat();
    logo_.paint(g, tile, *skin_, branding_);
    const Problem p = outbox_.problem();
    const bool offline = p == Problem::Unreachable;
    if (thanking()) {
        paintBadge(g, tile, t, t.ok.fg, Icon::Check);
    } else if (outbox_.state() == FeedbackOutbox::State::Sending) {
        paintBadge(g, tile, t, t.info.fg, Icon::Empty, turn_ * juce::MathConstants<float>::twoPi);
    } else if (p != Problem::NoProblem) {
        paintBadge(g, tile, t, t.warn.fg, offline ? Icon::WifiOff : Icon::Alert);
    }
    if (branding_.poweredBy) {
        g.setColour(t.divider);
        g.fillRect(0, footTop_, getWidth(), 1);
    }
    if (thanking()) {
        paintThanks(g);
    } else if (!problemBox_.isEmpty()) {
        paintToneBox(g, problemBox_, t, copied_ ? t.info : t.warn,
                     copied_   ? Icon::Copy
                     : offline ? Icon::WifiOff
                               : Icon::Alert);
    }
    paintButtonShadows(g, *this, t);
}

/// A ring that closes, then a tick.
void FeedbackComponent::paintThanks(juce::Graphics& g) {
    const Theme& t = theme();
    const auto area = ring_.toFloat();
    const auto eased = [](float v) {
        const float left = 1.0F - std::clamp(v, 0.0F, 1.0F);
        return 1.0F - left * left * left;
    };
    const float round = eased(ringDrawn_ / 0.7F);
    const float tick = eased((ringDrawn_ - 0.5F) / 0.5F);
    g.setColour(t.ok.glass.top);
    g.fillEllipse(area);
    juce::Path ring;
    ring.addCentredArc(area.getCentreX(), area.getCentreY(), area.getWidth() / 2.0F - 1.25F,
                       area.getHeight() / 2.0F - 1.25F, 0.0F, 0.0F,
                       round * juce::MathConstants<float>::twoPi, true);
    g.setColour(t.ok.fg);
    g.strokePath(ring, {2.5F, juce::PathStrokeType::curved, juce::PathStrokeType::rounded});
    if (tick > 0.0F) {
        drawIcon(g, Icon::Check, area.withSizeKeepingCentre(32.0F * tick, 32.0F * tick),
                 t.ok.fg.withMultipliedAlpha(tick), 2.5F);
    }
}

void FeedbackComponent::paintOverChildren(juce::Graphics& g) {
    juce::Component* focused = juce::Component::getCurrentlyFocusedComponent();
    if (!skin_->focusVisible() || focused == nullptr || focused == this || !isParentOf(focused) ||
        !focused->isShowing()) {
        return;
    }
    const auto r = getLocalArea(focused, focused->getLocalBounds()).toFloat();
    skin_->drawFocusRing(g, r, skin_->focusRadius(*focused), juce::Colours::transparentBlack);
}

} // namespace afterglow::juce_adapter
