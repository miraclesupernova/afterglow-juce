// FeedbackComponent's keys and its focus ring. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {
namespace {

/// Whether a key is typing or moves in text: the form's, even while no field takes it. A host
/// would play on space, or delete a clip.
bool typingKey(const juce::KeyPress& key) {
    const auto mods = key.getModifiers();
    if (mods.isCommandDown() || mods.isCtrlDown() || key.isKeyCode(juce::KeyPress::tabKey)) {
        return false;
    }
    for (const int code :
         {juce::KeyPress::returnKey, juce::KeyPress::deleteKey, juce::KeyPress::backspaceKey,
          juce::KeyPress::leftKey, juce::KeyPress::rightKey, juce::KeyPress::upKey,
          juce::KeyPress::downKey, juce::KeyPress::homeKey, juce::KeyPress::endKey,
          juce::KeyPress::pageUpKey, juce::KeyPress::pageDownKey}) {
        if (key.isKeyCode(code)) {
            return true;
        }
    }
    return key.getTextCharacter() >= ' ';
}

} // namespace

bool FeedbackComponent::keyPressed(const juce::KeyPress& key) {
    keysLast_ = true;
    skin_->setFocusVisible(true);
    if (key.isKeyCode(juce::KeyPress::escapeKey)) {
        if (onClose == nullptr) {
            return false; // the host's, and nothing to close later either
        }
        close();
        return true;
    }
    if (key.isKeyCode(juce::KeyPress::returnKey) && key.getModifiers().isCommandDown()) {
        if (!thanking()) {
            send();
        }
        return true;
    }
    return typingKey(key);
}

bool FeedbackComponent::keyStateChanged(bool isKeyDown) {
    return isKeyDown && !juce::ModifierKeys::currentModifiers.isCommandDown();
}

// Any part's clicks come here too (the form listens to its children's mouse).
void FeedbackComponent::mouseDown(const juce::MouseEvent&) {
    keysLast_ = false;
    skin_->setFocusVisible(false);
    repaint();
}

void FeedbackComponent::globalFocusChanged(juce::Component* focused) {
    if (focused != nullptr && isParentOf(focused)) {
        skin_->setFocusVisible(keysLast_);
        keepTypingInReaper(*focused);
    }
    if (showing_) {
        repaint();
    }
}

} // namespace afterglow::juce_adapter
