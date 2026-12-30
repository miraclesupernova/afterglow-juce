// The test runner: JUCE initialised once (the controller posts to its message thread), and
// the pluginConfig() every module build needs: only its key, for the screens' "Test mode" mark
// (the tests pass their backends).
#include "build_key.hpp"

#include <afterglow_juce/afterglow_juce.h>
#include <catch2/catch_session.hpp>

afterglow::juce_adapter::PluginConfig afterglow::juce_adapter::pluginConfig() {
    PluginConfig config;
    config.api.publishableKey = afterglow::test::buildKey();
    return config;
}

std::string& afterglow::test::buildKey() {
    static std::string key;
    return key;
}

#if defined(__linux__)
namespace afterglow::test {
void createWindowManagerAtoms(); // x11_atoms.cpp
} // namespace afterglow::test
#endif

int main(int argc, char* argv[]) {
#if defined(__linux__)
    afterglow::test::createWindowManagerAtoms(); // before JUCE first looks them up
#endif
    const juce::ScopedJuceInitialiser_GUI juce;
    // The tests read English, whatever language this computer speaks.
    afterglow::juce_adapter::ScreenText::setDefaultLanguage(
        afterglow::juce_adapter::ScreenLanguage::English);
    return Catch::Session().run(argc, argv);
}
