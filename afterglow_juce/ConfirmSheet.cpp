// ConfirmSheet: the sheet that asks before removing the licence from this computer. Included by
// afterglow_juce.cpp.

namespace afterglow::juce_adapter::detail {

ConfirmSheet::ConfirmSheet() {
    for (auto* l : {&title_, &body_}) {
        addAndMakeVisible(*l);
    }
    setButtonRole(cancel_, ButtonRole::secondary);
    setButtonRole(confirm_, ButtonRole::dangerFilled);
    setButtonIcon(confirm_, Icon::trash);
    for (auto* b : {&cancel_, &confirm_}) {
        b->setMouseCursor(juce::MouseCursor::PointingHandCursor);
        addAndMakeVisible(*b);
    }
    cancel_.onClick = [this] {
        if (onCancel) {
            onCancel();
        }
    };
    confirm_.onClick = [this] {
        if (onConfirm) {
            onConfirm();
        }
    };
    // Tab goes round Cancel and Remove, never behind the sheet.
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
    setWantsKeyboardFocus(false);
}

void ConfirmSheet::setWords(const juce::String& title, const juce::String& body,
                            const juce::String& cancel, const juce::String& confirm) {
    title_.setWords(title);
    body_.setWords(body);
    cancel_.setButtonText(cancel);
    confirm_.setButtonText(confirm);
    setTitle(title);
    resized();
}

void ConfirmSheet::open() {
    setVisible(true);
    toFront(false);
    resized();
    // Cancel first: Enter then cancels, and removing takes a deliberate move.
    if (isShowing()) {
        cancel_.grabKeyboardFocus();
    }
    if (auto* h = getAccessibilityHandler()) {
        h->grabFocus();
    }
}

void ConfirmSheet::close() {
    setVisible(false);
}

void ConfirmSheet::resized() {
    const Theme& t = themeOf(*this);
    const bool roomy = getWidth() >= 500 && getHeight() >= 460;
    const int width = std::min(roomy ? 360 : 340, getWidth() - 24);
    const int pad = 20;
    const int inner = width - 2 * pad;
    const int titleH = title_.heightFor(inner);
    const int bodyH = body_.heightFor(inner);
    const int height = pad + titleH + 8 + bodyH + 16 + t.controls.buttonHeight + pad;
    const int top = (roomy ? t.roomy.pad : t.compact.pad) + 40;
    sheet_ = {(getWidth() - width) / 2, top, width, height};
    auto r = sheet_.reduced(pad);
    title_.setBounds(r.removeFromTop(titleH));
    r.removeFromTop(8);
    body_.setBounds(r.removeFromTop(bodyH));
    auto row = r.removeFromBottom(t.controls.buttonHeight);
    const auto best = [&row](juce::TextButton& b) {
        return b.getBestWidthForHeight(row.getHeight());
    };
    confirm_.setBounds(row.removeFromRight(best(confirm_)));
    row.removeFromRight(8);
    cancel_.setBounds(row.removeFromRight(best(cancel_)));
    title_.setColour(juce::Label::textColourId, t.text);
    body_.setColour(juce::Label::textColourId, t.text2);
}

void ConfirmSheet::paint(juce::Graphics& g) {
    const Theme& t = themeOf(*this);
    g.fillAll(t.scrim); // flat: no blur
    const auto sheet = sheet_.toFloat();
    juce::Path shape;
    shape.addRoundedRectangle(sheet, t.radii.sheet);
    juce::DropShadow(t.sheetShadow.colour, t.sheetShadow.radius, t.sheetShadow.offset)
        .drawForPath(g, shape);
    g.setColour(t.surface);
    g.fillPath(shape);
    g.setColour(t.divider);
    g.drawRoundedRectangle(sheet.expanded(0.5F), t.radii.sheet + 0.5F, 1.0F);
    // The buttons' shadows, under them.
    for (auto* b : {&cancel_, &confirm_}) {
        juce::Path p;
        p.addRoundedRectangle(b->getBounds().toFloat(), t.radii.control);
        juce::DropShadow(t.buttonShadow.colour, t.buttonShadow.radius, t.buttonShadow.offset)
            .drawForPath(g, p);
    }
}

void ConfirmSheet::paintOverChildren(juce::Graphics& g) {
    const SkinLookAndFeel& skin = skinOf(*this);
    if (!skin.focusVisible()) {
        return;
    }
    for (auto* b : {&cancel_, &confirm_}) {
        if (b->hasKeyboardFocus(false) || b == previewFocus) {
            skin.drawFocusRing(g, b->getBounds().toFloat(), skin.theme().radii.control,
                               skin.theme().surface);
        }
    }
}

bool ConfirmSheet::keyPressed(const juce::KeyPress& key) {
    if (key.isKeyCode(juce::KeyPress::escapeKey)) {
        cancel_.triggerClick();
        return true;
    }
    return false;
}

std::unique_ptr<juce::AccessibilityHandler> ConfirmSheet::createAccessibilityHandler() {
    return std::make_unique<juce::AccessibilityHandler>(*this,
                                                        juce::AccessibilityRole::dialogWindow);
}

} // namespace afterglow::juce_adapter::detail
