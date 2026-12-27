// FeedbackWindow and PluginFeedback: the form in a window of its own. Included by
// afterglow_juce.cpp.

namespace afterglow::juce_adapter {

FeedbackWindow::FeedbackWindow(FeedbackOutbox& outbox, const juce::String& title)
    : juce::DocumentWindow(title, themeFor(Branding{}).bg,
                           juce::DocumentWindow::closeButton |
                               juce::DocumentWindow::minimiseButton),
      form_(new FeedbackComponent(outbox)) {
    setUsingNativeTitleBar(true);
    form_->onClose = [this] { closeButtonPressed(); };
    form_->setSize(FeedbackComponent::kWidth, FeedbackComponent::kHeight);
    setContentOwned(form_, true);
    setResizable(true, false); // by the system's own edges, no corner grip
    applyLimits();
}

FeedbackWindow::~FeedbackWindow() {
    opening_.finish();
    form_ = nullptr; // a form that goes with the focus gives it to the window: focusGained()
    clearContentComponent();
}

void FeedbackWindow::open() {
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
    form_->focusFirst();
}

void FeedbackWindow::closeButtonPressed() {
    setVisible(false);
    opening_.finish();
}

/// On Linux the system says late that the window has the focus, and JUCE before 9.0.6 answers by
/// focusing the window itself: off the message the user is about to type in. A click on the
/// window's bare parts leaves the keyboard where it goes.
void FeedbackWindow::focusGained(FocusChangeType cause) {
    if (form_ != nullptr && cause != focusChangedByMouseClick) {
        form_->focusFirst();
    }
}

void FeedbackWindow::applyLimits() {
    const auto frame = frameAround(*this);
    const int w = frame.getLeftAndRight();
    const int h = frame.getTopAndBottom();
    setResizeLimits(FeedbackComponent::kMinWidth + w, FeedbackComponent::kMinHeight + h,
                    kMaxWidth + w, kMaxHeight + h);
}

void FeedbackWindow::setBranding(Branding branding) {
    form_->setBranding(std::move(branding));
    setBackgroundColour(form_->skin().theme().bg); // the theme the form derived
}

void PluginFeedback::open() {
    window().open();
}

FeedbackWindow& PluginFeedback::window() {
    if (window_ == nullptr) {
        const ScreenText& t = text_ ? *text_ : ScreenText::standard();
        const juce::String product = productNameOf(branding_);
        window_ = std::make_unique<FeedbackWindow>(
            outbox_, t(Msg::FeedbackWindowTitle,
                       {{"product", product.isNotEmpty() ? product : t(Msg::ProductUnnamed)}}));
        window_->form().setText(text_);
        window_->setBranding(branding_);
    }
    return *window_;
}

void PluginFeedback::setBranding(Branding branding) {
    branding_ = std::move(branding);
    if (window_ != nullptr) {
        window_->setBranding(branding_);
    }
}

void PluginFeedback::setText(std::shared_ptr<const ScreenText> text) {
    text_ = std::move(text);
    if (window_ != nullptr) {
        window_->form().setText(text_);
    }
}

} // namespace afterglow::juce_adapter
