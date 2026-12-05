/// @file PluginConfig.h
/// What a plugin build tells the SDK about its seller: account, product, publishable key and
/// signing keys (ApiConfig), and the API to call.
///
/// The plugin defines afterglow::juce_adapter::pluginConfig() in one of its own source files.
/// Every instance and format of the plugin calls it, so it must return the same values each
/// time; a build without it fails to link, not quietly at a customer's.
///
///     afterglow::juce_adapter::PluginConfig afterglow::juce_adapter::pluginConfig() {
///         afterglow::juce_adapter::PluginConfig c;
///         c.api.accountId = "acc_...";
///         c.api.productId = "prd_...";
///         c.api.publishableKey = "agpk_live_...";
///         c.api.keys = {*afterglow::parsePublicKey("sgk_...", "base64url...")};
///         return c;
///     }
#pragma once

#include <afterglow/api_client.hpp>

namespace afterglow::juce_adapter {

/// A plugin build's licensing configuration.
struct PluginConfig {
    ApiConfig api; ///< Checked by validConfig(); a build that fails it reports BAD_CONFIG.
    /// The API's base URL, without a trailing slash.
    juce::String apiBase{kProductionApiBase.data(), kProductionApiBase.size()};
    /// Send this computer's name, OS, host, plugin format and version on activation and
    /// validation, so the customer and the merchant recognise it in the portal and
    /// the console. The computer's name can be personal ("Mira's MacBook"): turn this off if
    /// the plugin must not send it.
    bool sendDeviceDetails = true;
    /// The product has a trial the activation screen offers ("Start trial"). Turn it off for a
    /// product sold without one: the button is hidden. The screen also hides it, for the rest
    /// of the session, once the server says this product has no trial (NOT_FOUND).
    bool offersTrial = true;
};

/// This computer as JUCE sees it: its name and OS; the host and the plugin format where the
/// plugin build has juce_audio_processors (every plugin does); the build's version. Fields
/// JUCE cannot tell are empty.
DeviceDetails thisComputer();

/// Defined by the plugin. See the file comment.
PluginConfig pluginConfig();

} // namespace afterglow::juce_adapter
