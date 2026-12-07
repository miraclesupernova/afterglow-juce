// The demo's seller, from the build's cache variables (CMakeLists.txt). A build that sets none
// (the Projucer project, AfterglowDemo.jucer) shows BAD_CONFIG until they are set.
#include <afterglow_juce/afterglow_juce.h>

#ifndef AFTERGLOW_DEMO_ACCOUNT
#define AFTERGLOW_DEMO_ACCOUNT ""
#endif
#ifndef AFTERGLOW_DEMO_PRODUCT
#define AFTERGLOW_DEMO_PRODUCT ""
#endif
#ifndef AFTERGLOW_DEMO_KEY
#define AFTERGLOW_DEMO_KEY ""
#endif
#ifndef AFTERGLOW_DEMO_SIGNING_KEYS
#define AFTERGLOW_DEMO_SIGNING_KEYS ""
#endif
#ifndef AFTERGLOW_DEMO_API
#define AFTERGLOW_DEMO_API "https://api.afterglow.audio"
#endif

afterglow::juce_adapter::PluginConfig afterglow::juce_adapter::pluginConfig() {
    PluginConfig c;
    c.api.accountId = AFTERGLOW_DEMO_ACCOUNT;
    c.api.productId = AFTERGLOW_DEMO_PRODUCT;
    c.api.publishableKey = AFTERGLOW_DEMO_KEY;
    for (const auto& item : juce::StringArray::fromTokens(AFTERGLOW_DEMO_SIGNING_KEYS, " ", "")) {
        const auto key =
            afterglow::parsePublicKey(item.upToFirstOccurrenceOf(":", false, false).toStdString(),
                                      item.fromFirstOccurrenceOf(":", false, false).toStdString());
        if (key) {
            c.api.keys.push_back(*key);
        }
    }
    c.apiBase = AFTERGLOW_DEMO_API;
    // Migration from an "earlier version": the demo's stand-in for another licensing
    // system's file. Put any file there to try it; with none, nothing is sent.
    c.findLicenseToMigrate = [] {
        const auto file = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                              .getChildFile("Afterglow Demo Legacy/license.key");
        juce::MemoryBlock bytes; // byte for byte: text loading can drop a byte order mark
        if (!file.loadFileAsData(bytes)) {
            return LegacyLicense::none();
        }
        return LegacyLicense::file(bytes);
    };
    return c;
}
