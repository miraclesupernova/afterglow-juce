// FloatWithHost: the SDK's windows above the plugin in Pro Tools. Included by
// afterglow_juce.cpp.

namespace afterglow::juce_adapter::detail {

bool hostFloatsPlugins() {
    return hostFacts().floatsPlugins;
}

FloatWithHost::FloatWithHost(juce::TopLevelWindow& window, std::function<bool()> hostFloats,
                             std::function<bool()> hostInFront)
    : window_(window), hostFloats_(std::move(hostFloats)), hostInFront_(std::move(hostInFront)) {}

FloatWithHost::~FloatWithHost() {
    stopTimer();
}

void FloatWithHost::opening() {
    if (hostFloats_()) {
        window_.setAlwaysOnTop(true); // the click that opens it is in the host: it is active
        startTimerHz(5);
    }
}

void FloatWithHost::follow() {
    if (!window_.isVisible()) {
        stopTimer(); // closed: opening() starts it again
        return;
    }
    const bool floats = hostInFront_();
    if (window_.isAlwaysOnTop() != floats) {
        window_.setAlwaysOnTop(floats);
    }
}

} // namespace afterglow::juce_adapter::detail
