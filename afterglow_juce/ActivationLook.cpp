// ActivationComponent's look: its words, theme and colours. How it paints is in
// ActivationPaint.cpp. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {

void ActivationComponent::setText(std::shared_ptr<const ScreenText> words) {
    text_ = std::move(words);
    applyText();
    refresh();
}

void ActivationComponent::applyText() {
    const ScreenText& t = text();
    skin_->setJapanese(t.japanese());
    // What a screen reader names the window: the product's licence.
    const juce::String product = productName();
    setTitle(t(Msg::WindowTitle,
               {{"product", product.isNotEmpty() ? product : t(Msg::ProductUnnamed)}}));
    const std::pair<juce::Button*, Msg> labels[] = {
        {&activate_, Msg::ButtonActivate},
        {&trial_, Msg::ButtonTrial},
        {&check_, Msg::ButtonCheck},
        {&deactivate_, Msg::ButtonRemove},
        {&release_, Msg::ButtonGiveBack},
        {&lease_, Msg::ButtonLease},
        {&borrow_, Msg::ButtonBorrow},
        {&saveRequest_, Msg::ButtonSaveRequest},
        {&loadFile_, Msg::ButtonLoadFile},
        {&signIn_, Msg::ButtonSignIn},
        {&openPage_, Msg::ButtonOpenPage},
        {&copyLink_, Msg::ButtonCopyLink},
        {&cancelSignIn_, Msg::ButtonCancel},
        {&diagnostics_, Msg::ButtonCopyDiagnostics},
        {&otherSerial_, Msg::ButtonOtherSerial},
        {&back_, Msg::ButtonBack},
        {&beta_, Msg::ButtonBeta},
        {&news_, Msg::ButtonNews},
    };
    for (const auto& [button, message] : labels) {
        button->setButtonText(t(message));
    }
    serial_.setTextToShowWhenEmpty(t(Msg::FieldSerial), theme().placeholder);
    email_.setTextToShowWhenEmpty(t(Msg::FieldEmail), theme().placeholder);
    // A field's placeholder goes once it is typed in: its name stays for a screen reader.
    serial_.setTitle(t(Msg::FieldSerial));
    email_.setTitle(t(Msg::FieldEmail));
    tabs_.setTitle(t(Msg::TabsTitle));
    signInText_.setWords(t(Msg::MessageSignInHint));
    codeCaption_.setWords(t(Msg::SignInWaiting));
    dropHint_.setWords(t(Msg::HintDropFile));
    or_.setWords(t(Msg::DividerOr));
    step1_.setWords(t(Msg::StepSaveRequest));
    step2_.setWords(t(Msg::StepLoadFile));
    updatesTitle_.setWords(t(Msg::CaptionUpdates));
    overlayTitle_.setWords(t(Msg::MessageDropFile));
    poweredBy_.setText(t);
}

void ActivationComponent::setBranding(Branding branding) {
    branding_ = std::move(branding);
    logo_.reset(); // its logo, name or typeface may differ
    // The theme colours the window's own parts either way; the skin draws the buttons and
    // fields only when it is the component's LookAndFeel, not one the plugin set.
    auto fresh = std::make_unique<SkinLookAndFeel>(branding_);
    fresh->setFocusVisible(skin_->focusVisible());
    fresh->setJapanese(text().japanese());
    fresh->setCompact(skin_->compact());
    const bool ours = &getLookAndFeel() == skin_.get();
    if (ours) {
        setLookAndFeel(fresh.get());
    }
    skin_ = std::move(fresh);
    poweredBy_.setVisible(branding_.poweredBy);
#if JUCE_DEBUG
    // The plugin owns its contrast: said, never changed.
    for (const auto& issue : themeIssues(theme())) {
        DBG("Afterglow: " << issue.what << " reads at " << juce::String(issue.ratio, 2)
                          << ":1, under WCAG AA's " << juce::String(issue.needed, 1) << ":1");
    }
#endif
    applyColours();
    applyText();
    refresh();
}

void ActivationComponent::applyColours() {
    const Theme& t = theme();
    for (juce::Label* l : std::initializer_list<juce::Label*>{
             &headline_, &section_, &updatesTitle_, &includes_, &step1_, &step2_, &cardLine_,
             &calloutText_, &code_, &signInText_, &notice_, &overlayTitle_, &update_.line()}) {
        l->setColour(juce::Label::textColourId, t.text);
    }
    for (auto* l : {&eyebrow_, &hint_, &dropHint_, &or_, &cardCaption_, &linkLead_, &codeCaption_,
                    &overlayText_, &copiedNote_}) {
        l->setColour(juce::Label::textColourId, t.text2);
    }
    calloutCaption_.setColour(juce::Label::textColourId, captionColour(t));
    message_.setColour(juce::Label::textColourId, messageIsError_ ? t.bad.fg : t.text2);
    hint_.setColour(juce::Label::textColourId, fieldRefused_ ? t.bad.fg : t.text2);
    for (auto* e : {&serial_, &email_}) {
        // The serial in the monospaced face once there is one; its placeholder in words.
        const bool mono = e == &serial_ && e->getText().isNotEmpty();
        const auto font = mono ? skin_->monoFont(t.type.mono, 400) : skin_->font(TextRole::Body);
        e->setFont(font);
        e->applyFontToAllText(font);
        e->setJustification(juce::Justification::centredLeft);
        e->setIndents(t.controls.fieldPadX, 0);
        e->setBorder({});
        e->setTextToShowWhenEmpty(e->getTextToShowWhenEmpty(), t.placeholder);
        e->setColour(juce::TextEditor::textColourId,
                     e->isEnabled() ? t.text : t.text.withMultipliedAlpha(0.55F));
        e->applyColourToAllText(e->findColour(juce::TextEditor::textColourId));
        e->setColour(juce::TextEditor::backgroundColourId, t.field);
    }
    poweredBy_.applyColours(*skin_);
    repaint();
}

} // namespace afterglow::juce_adapter
