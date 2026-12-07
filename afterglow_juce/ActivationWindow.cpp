// ActivationWindow: the screens in a window of their own. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {

ActivationWindow::ActivationWindow(LicenseController& controller, const juce::String& title)
    : juce::DocumentWindow(title, juce::Colour(skin::kDark.bg),
                           juce::DocumentWindow::closeButton |
                               juce::DocumentWindow::minimiseButton),
      screens_(new ActivationComponent(controller)) {
    setUsingNativeTitleBar(true);
    screens_->setSize(kWidth, kHeight);
    setContentOwned(screens_, true);
    setResizable(false, false);
}

ActivationWindow::~ActivationWindow() {
    clearContentComponent();
}

void ActivationWindow::open() {
    if (!placed_) {
        centreWithSize(getWidth(), getHeight());
        placed_ = true;
    }
    setVisible(true);
    toFront(true);
}

void ActivationWindow::closeButtonPressed() {
    setVisible(false);
}

} // namespace afterglow::juce_adapter
