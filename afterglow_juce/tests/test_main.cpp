// The test runner: JUCE initialised once (the controller posts to its message thread), and
// the pluginConfig() every module build needs, unused here (the tests pass their backends).
#include <afterglow_juce/afterglow_juce.h>
#include <catch2/catch_session.hpp>

afterglow::juce_adapter::PluginConfig afterglow::juce_adapter::pluginConfig() {
    return {};
}

int main(int argc, char* argv[]) {
    const juce::ScopedJuceInitialiser_GUI juce;
    return Catch::Session().run(argc, argv);
}
