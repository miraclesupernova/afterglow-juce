// The demo's seller, from the build's cache variables (CMakeLists.txt).
#include <afterglow_juce/afterglow_juce.h>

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
    return c;
}
