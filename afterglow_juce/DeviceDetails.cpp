// thisComputer(): what the plugin says about the computer. Included by
// afterglow_juce.cpp.

namespace afterglow::juce_adapter {

DeviceDetails thisComputer() {
    DeviceDetails d;
    d.name = juce::SystemStats::getComputerName().toStdString();
    d.os = juce::SystemStats::getOperatingSystemName().toStdString();
#if JUCE_MODULE_AVAILABLE_juce_audio_processors
    const juce::PluginHostType host;
    if (host.type != juce::PluginHostType::UnknownHost) {
        d.host = host.getHostDescription();
    }
    const auto wrapper = juce::PluginHostType::getPluginLoadedAs();
    if (wrapper != juce::AudioProcessor::wrapperType_Undefined) {
        d.format = juce::AudioProcessor::getWrapperTypeDescription(wrapper);
    }
#endif
#ifdef JucePlugin_VersionString
    d.pluginVersion = JucePlugin_VersionString;
#endif
    return d;
}

} // namespace afterglow::juce_adapter
