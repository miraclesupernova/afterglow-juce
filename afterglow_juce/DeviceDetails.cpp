// thisBuild() and thisComputer(): what the plugin says about the computer. Included by
// afterglow_juce.cpp.

#if JUCE_MAC
#include <SystemConfiguration/SystemConfiguration.h>
#endif

namespace afterglow::juce_adapter {

std::string shortComputerName(const std::string& hostName) {
    // A network host name ("MacBook-Pro.lan", "studio.example.com") keeps its first label;
    // a name with a space in it is one its owner typed, kept whole.
    if (hostName.find(' ') != std::string::npos) {
        return hostName;
    }
    const auto dot = hostName.find('.');
    return dot == 0 || dot == std::string::npos ? hostName : hostName.substr(0, dot);
}

namespace {

/// The name the owner gave the computer: on a Mac, the one in Settings > General > Sharing
/// ("Ana's MacBook Pro"), not the network's host name, which a router may suffix with its
/// domain ("MacBook-Pro.lan"). Elsewhere, JUCE's name without its domain. On a Mac it is read
/// from the system's own configuration, never the network: NSHost's name can wait on DNS,
/// and this runs before the licence loads.
std::string ownersComputerName() {
#if JUCE_MAC
    if (CFStringRef name = SCDynamicStoreCopyComputerName(nullptr, nullptr)) {
        char buffer[256] = {};
        const bool ok = CFStringGetCString(name, buffer, sizeof buffer, kCFStringEncodingUTF8);
        CFRelease(name);
        if (ok && buffer[0] != '\0') {
            return std::string(buffer);
        }
    }
#endif
    return shortComputerName(juce::SystemStats::getComputerName().toStdString());
}

} // namespace

DeviceDetails thisBuild() {
    DeviceDetails d;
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

DeviceDetails thisComputer() {
    DeviceDetails d = thisBuild();
    d.name = ownersComputerName();
    return d;
}

} // namespace afterglow::juce_adapter
