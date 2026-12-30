// ActivationComponent's keys, focus and confirm sheet: Enter for the primary, Esc to go back,
// the focus ring for the keyboard only. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {
namespace {

/// Tab while the sheet asks: its own parts only, whatever had the focus before.
class SheetTraverser : public juce::ComponentTraverser {
  public:
    explicit SheetTraverser(juce::Component& sheet) : sheet_(sheet) {}
    juce::Component* getDefaultComponent(juce::Component*) override {
        return keys_.getDefaultComponent(&sheet_);
    }
    juce::Component* getNextComponent(juce::Component* current) override {
        return inside(current) ? keys_.getNextComponent(current) : getDefaultComponent(nullptr);
    }
    juce::Component* getPreviousComponent(juce::Component* current) override {
        return inside(current) ? keys_.getPreviousComponent(current) : getDefaultComponent(nullptr);
    }
    std::vector<juce::Component*> getAllComponents(juce::Component*) override {
        return keys_.getAllComponents(&sheet_);
    }

  private:
    bool inside(juce::Component* c) const { return c != nullptr && sheet_.isParentOf(c); }
    juce::Component& sheet_;
    juce::KeyboardFocusTraverser keys_;
};

} // namespace

void ActivationComponent::removeClicked() {
    const ScreenText& t = text();
    const juce::String product =
        productName().isNotEmpty() ? productName() : t(Msg::ProductUnnamed);
    sheet_.setWords(t(Msg::SheetRemoveTitle), t(Msg::SheetRemoveBody, {{"product", product}}),
                    t(Msg::ButtonCancel), t(Msg::ButtonRemoveConfirm));
    sheet_.setBounds(getLocalBounds());
    const View& v = controller_.view();
    sheetState_ = v.snapshot.state;
    sheetLicence_ = v.licenseId;
    setBehindSheetReachable(false);
    sheet_.open();
}

void ActivationComponent::closeSheet() {
    sheet_.close();
    setBehindSheetReachable(true);
}

/// The window behind the sheet, to a screen reader: hidden while the sheet asks.
void ActivationComponent::setBehindSheetReachable(bool reachable) {
    for (auto* c : getChildren()) {
        if (c != &sheet_) {
            c->setAccessible(reachable);
        }
    }
}

std::unique_ptr<juce::ComponentTraverser> ActivationComponent::createKeyboardFocusTraverser() {
    if (sheet_.isVisible()) {
        return std::make_unique<SheetTraverser>(sheet_);
    }
    return juce::Component::createKeyboardFocusTraverser();
}

juce::Button* ActivationComponent::primaryButton() {
    for (auto* b : getChildren()) {
        auto* button = dynamic_cast<juce::Button*>(b);
        if (button != nullptr && button->isVisible() && button->isEnabled() &&
            buttonRole(*button) == ButtonRole::Primary) {
            return button;
        }
    }
    return nullptr;
}

bool ActivationComponent::goBack() {
    if (sheet_.isVisible()) {
        sheet_.cancelButton().triggerClick();
    } else if (controller_.view().signIn) {
        cancelSignIn_.triggerClick();
    } else if (enteringSerial_) {
        leaveOtherSerial();
    } else {
        return false;
    }
    return true;
}

void ActivationComponent::leaveOtherSerial() {
    enteringSerial_ = false;
    refresh();
    // The focus back on the way in, wherever the state shows it.
    for (auto* b : {&otherSerial_, &serialLink_}) {
        if (b->isShowing()) {
            b->grabKeyboardFocus();
            break;
        }
    }
}

bool ActivationComponent::keyPressed(const juce::KeyPress& key) {
    keysLast_ = true;
    skin_->setFocusVisible(true);
    if (key.isKeyCode(juce::KeyPress::escapeKey)) {
        return goBack();
    }
    if (key.isKeyCode(juce::KeyPress::returnKey) && !sheet_.isVisible()) {
        if (auto* b = primaryButton()) {
            b->triggerClick();
            return true;
        }
    }
    return false;
}

// Any part's clicks come here too (the window listens to its children's mouse).
void ActivationComponent::mouseDown(const juce::MouseEvent&) {
    keysLast_ = false;
    skin_->setFocusVisible(false);
    repaint();
}

void ActivationComponent::globalFocusChanged(juce::Component* focused) {
    if (focused != nullptr && isParentOf(focused)) {
        // By the last input, not by how this focus moved: a click whose action moves the focus
        // (the serial link to the field) shows no ring; the keyboard's next key will.
        skin_->setFocusVisible(keysLast_);
        keepTypingInReaper(*focused);
    }
    repaint();
}

std::unique_ptr<juce::AccessibilityHandler> ActivationComponent::createAccessibilityHandler() {
    return std::make_unique<juce::AccessibilityHandler>(*this,
                                                        juce::AccessibilityRole::dialogWindow);
}

} // namespace afterglow::juce_adapter
