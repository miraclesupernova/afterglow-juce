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
    // The system's own edges resize it: no corner grip drawn over the screens' foot.
    setResizable(true, false);
    setResizeLimits(kMinWidth, kMinHeight, kMaxWidth, kMaxHeight);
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

void ActivationWindow::setScreenSize(int width, int height) {
    setContentComponentSize(std::clamp(width, kMinWidth, kMaxWidth),
                            std::clamp(height, kMinHeight, kMaxHeight));
}

void ActivationWindow::setBranding(Branding branding) {
    setBackgroundColour(juce::Colour(brandedPalette(branding).bg));
    screens_->setBranding(std::move(branding));
}

} // namespace afterglow::juce_adapter
