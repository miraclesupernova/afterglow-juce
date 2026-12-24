// HostFacts: which host this is. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter::detail {

HostFacts& hostFacts() {
    static HostFacts facts = [] {
        HostFacts f;
#if JUCE_MODULE_AVAILABLE_juce_audio_processors
        const juce::PluginHostType host;
        f.floatsPlugins =
            juce::PluginHostType::getPluginLoadedAs() == juce::AudioProcessor::wrapperType_AAX ||
            host.isProTools();
        f.reaper = host.isReaper();
#endif
        return f;
    }();
    return facts;
}

} // namespace afterglow::juce_adapter::detail
