// WindowOpening. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter::detail {

void WindowOpening::play() {
    if (prefersReducedMotion()) {
        finish();
        return;
    }
    startedMs_ = juce::Time::getMillisecondCounterHiRes();
    show(0.0);
    startTimerHz(60);
}

void WindowOpening::finish() {
    stopTimer();
    show(1.0);
}

void WindowOpening::timerCallback() {
    const double done = (juce::Time::getMillisecondCounterHiRes() - startedMs_) / kMs;
    if (done >= 1.0) {
        finish();
    } else {
        show(done);
    }
}

void WindowOpening::show(double done) {
    const auto left = static_cast<float>(std::pow(1.0 - done, 3.0)); // fast, then settling
    content_.setAlpha(1.0F - left);
    content_.setTransform(juce::AffineTransform::translation(0.0F, kRise * left));
}

} // namespace afterglow::juce_adapter::detail
