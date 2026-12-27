// ActivationWindow: the screens in a window of their own. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {
namespace {

/// A window's own frame with the system's: JUCE applies resize limits to both together.
juce::BorderSize<int> frameAround(juce::DocumentWindow& window) {
    auto frame = window.getContentComponentBorder();
    if (auto* peer = window.getPeer()) {
        if (const auto native = peer->getFrameSizeIfPresent()) {
            frame = {frame.getTop() + native->getTop(), frame.getLeft() + native->getLeft(),
                     frame.getBottom() + native->getBottom(),
                     frame.getRight() + native->getRight()};
        }
    }
    return frame;
}

} // namespace

ActivationWindow::ActivationWindow(LicenseController& controller, const juce::String& title)
    : juce::DocumentWindow(title, themeFor(Branding{}).bg,
                           juce::DocumentWindow::closeButton |
                               juce::DocumentWindow::minimiseButton),
      screens_(new ActivationComponent(controller)) {
    setUsingNativeTitleBar(true);
    screens_->setSize(kWidth, kHeight);
    setContentOwned(screens_, true);
    // The system's own edges resize it: no corner grip drawn over the screens' foot.
    setResizable(true, false);
    applyLimits();
}

ActivationWindow::~ActivationWindow() {
    opening_.finish();
    clearContentComponent();
}

void ActivationWindow::open() {
    if (!placed_) {
        centreWithSize(getWidth(), getHeight());
        placed_ = true;
    }
    float_.opening();
    if (!isVisible()) { // already open: only brought to the front
        opening_.play();
    }
    setVisible(true);
    applyLimits(); // a frame some systems report only once the window is shown
    toFront(true);
}

void ActivationWindow::closeButtonPressed() {
    setVisible(false);
    opening_.finish();
}

void ActivationWindow::applyLimits() {
    const auto frame = frameAround(*this);
    const int w = frame.getLeftAndRight();
    const int h = frame.getTopAndBottom();
    setResizeLimits(kMinWidth + w, kMinHeight + h, kMaxWidth + w, kMaxHeight + h);
}

void ActivationWindow::setScreenSize(int width, int height) {
    applyLimits();
    setContentComponentSize(std::clamp(width, kMinWidth, kMaxWidth),
                            std::clamp(height, kMinHeight, kMaxHeight));
}

void ActivationWindow::setBranding(Branding branding) {
    screens_->setBranding(std::move(branding));
    setBackgroundColour(screens_->skin().theme().bg); // the theme the screens derived
}

} // namespace afterglow::juce_adapter
