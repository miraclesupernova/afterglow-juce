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
#include <functional>
#include <string>

namespace afterglow::juce_adapter {

/// What an earlier version of the plugin left on this computer, for PluginConfig::
/// findLicenseToMigrate: the key the customer typed, its licence file, or nothing.
class LegacyLicense {
  public:
    enum class Kind { None, Key, File };

    /// Nothing found: the plugin starts as usual.
    static LegacyLicense none() { return {}; }
    /// The key as the customer typed it into the earlier version. Sent as an activation, so
    /// the seller's migration callback gets legacy_key.check.
    static LegacyLicense key(const juce::String& typed) {
        return {Kind::Key, typed.trim().toStdString()};
    }
    /// The earlier version's licence file, byte for byte: read it with
    /// juce::File::loadFileAsData, not as text, which can drop a byte order mark or change line
    /// endings and so break a signature on it. The seller's callback gets legacy_license.check.
    static LegacyLicense file(const juce::MemoryBlock& bytes) {
        if (bytes.getSize() == 0) {
            return {};
        }
        return {Kind::File,
                std::string(static_cast<const char*>(bytes.getData()), bytes.getSize())};
    }

    Kind kind() const noexcept { return data_.empty() ? Kind::None : kind_; }
    /// The key's text or the file's bytes.
    const std::string& data() const noexcept { return data_; }

  private:
    LegacyLicense() = default;
    LegacyLicense(Kind kind, std::string data) : kind_(kind), data_(std::move(data)) {}

    Kind kind_ = Kind::None;
    std::string data_;
};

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
    /// Finds the licence an earlier version of this plugin left on the computer, so
    /// a customer who updates finds it licensed. Called once on the worker thread, on a start
    /// with no Afterglow licence on this computer and none before; never while a host scans
    /// or on the audio or message thread. Return LegacyLicense::none() when there is nothing,
    /// as the default does. An exception counts as none.
    std::function<LegacyLicense()> findLicenseToMigrate;
};

/// This computer as JUCE sees it: its name and OS; the host and the plugin format where the
/// plugin build has juce_audio_processors (every plugin does); the build's version. Fields
/// JUCE cannot tell are empty.
DeviceDetails thisComputer();

/// Defined by the plugin. See the file comment.
PluginConfig pluginConfig();

} // namespace afterglow::juce_adapter
