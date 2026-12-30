/// @file PluginConfig.h
/// What a plugin build tells the SDK about its seller: account, product, publishable key and
/// signing keys (ApiConfig), and the API to call.
///
/// The plugin defines afterglow::juce_adapter::pluginConfig() in one of its own source files.
/// Every instance and format of the plugin calls it, so it must return the same values each
/// time; a build without it fails to link, not quietly at a customer's.
///
/// Threads: the SDK calls it on two, never on the audio thread. The licence worker calls it
/// when licensing starts, once for each instance; the message thread calls it for
/// each feedback message sent (FeedbackOutbox) and when the form shows a problem. Those calls can
/// come at the same moment, and so can two instances' workers. So it must be safe to call from
/// several threads at once: build the configuration from constants, read nothing another thread
/// writes, and wait for nothing (no lock the message thread may hold, no file, no network).
///
///     afterglow::juce_adapter::PluginConfig afterglow::juce_adapter::pluginConfig() {
///         afterglow::juce_adapter::PluginConfig c;
///         c.api.accountId = "acc_...";
///         c.api.productId = "prd_...";
///         c.api.publishableKey = "agpk_live_...";
///         if (auto key = afterglow::parsePublicKey("sgk_...", "base64url...")) {
///             c.api.keys.push_back(std::move(*key));
///         } else {
///             jassertfalse; // a key mistyped here: this build can't trust what it signs
///         }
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
    enum class Kind { Nothing, Key, File };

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

    Kind kind() const noexcept { return data_.empty() ? Kind::Nothing : kind_; }
    /// The key's text or the file's bytes.
    const std::string& data() const noexcept { return data_; }

  private:
    LegacyLicense() = default;
    LegacyLicense(Kind kind, std::string data) : kind_(kind), data_(std::move(data)) {}

    Kind kind_ = Kind::Nothing;
    std::string data_;
};

/// A plugin build's licensing configuration.
struct PluginConfig {
    ApiConfig api; ///< Checked by validConfig(); a build that fails it reports BAD_CONFIG.
    /// The API's base URL, without a trailing slash. HTTPS only: with any other base the build
    /// reports BAD_CONFIG and sends nothing, so a key or a serial never travels in the clear
    /// (plain HTTP to this computer itself, such as "http://127.0.0.1:8080", is allowed for a
    /// server under test).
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
    /// Where a customer buys the plugin: an https link to your store or product page. The
    /// screens show "Buy" while the plugin isn't licensed and during a trial, and "Renew" once
    /// a licence or subscription has expired; each opens this page in the browser. Empty, or
    /// not an https link: no button (Copy diagnostics says which).
    juce::String buyUrl;
    /// How long the plugin waits for the licence server to accept a connection, in
    /// milliseconds. Raise it for customers on slow or filtered networks. Clamped to 1 to 60
    /// seconds.
    int connectTimeoutMs = 10'000;
    /// How long one request may take, start to end, in milliseconds: an answer still coming
    /// then counts as none, as offline does. It bounds the connection too. Clamped to 1 to 120
    /// seconds.
    int requestDeadlineMs = 30'000;
    /// Finds the licence an earlier version of this plugin left on the computer, so
    /// a customer who updates finds it licensed. Called once on the worker thread, on a start
    /// with no Afterglow licence on this computer and none before; never while a host scans
    /// or on the audio or message thread. Return LegacyLicense::none() when there is nothing,
    /// as the default does. An exception counts as none. Read local files, nothing slower: a host
    /// that closes the plugin meanwhile waits for it, up to LicenseController::kCloseMs. Then it is
    /// let go: it ends by itself, its answer is ignored, and the binary stays loaded for it.
    std::function<LegacyLicense()> findLicenseToMigrate;
    /// Gets a line for each licensing call to the server and each change of licence state, on the
    /// message thread, for the plugin's own log: the reason behind the screen's words (the code,
    /// the HTTP status, the request ID, how long it took). Nothing secret or personal. If it
    /// throws, it isn't called again until the plugin is loaded again.
    std::function<void(const juce::String&)> onDiagnostic;
    /// The plugin's own machine ID, to identify computers by instead of the platform's: one
    /// your earlier licensing used, for example, so a computer stays the same device. Called
    /// on the worker thread when licensing starts, and again only until it answers well; the
    /// first good answer is kept until the plugin is loaded again. Licensing waits for it, so
    /// make it quick: no network, no dialogs. A host that closes the plugin meanwhile waits for it
    /// as it does for findLicenseToMigrate. It must give the same text on a computer every
    /// time, 16 to 256 printable ASCII characters (not all one).
    /// Return an empty string to use the platform's ID, as the default does. Text that breaks
    /// the rules, or an exception, leaves the computer without an ID for the session (it
    /// can't activate, and Copy diagnostics says why) rather than identifying it another way:
    /// a computer whose ID changes is a new device, and takes another seat.
    std::function<juce::String()> machineId;
    /// When the platform gives no usable machine ID (some virtual machines, containers and
    /// cloned systems), identify the computer by its name instead of refusing to activate.
    /// Off by default: two computers with one name are then one device, sharing a seat, and
    /// renaming a computer makes it a new one (containers often get a new name on each start).
    /// Its device IDs start "agn1_", so the console shows which ones they are. Never used while
    /// the platform's ID works. A name is easy to guess, so anyone with the account ID can test
    /// names against such an ID: leave this off if sendDeviceDetails is off for privacy.
    bool allowNameFallback = false;
    /// Where customers write to you for help. The feedback form offers it when a message can't
    /// be sent (feedback is off for your account, or the computer is offline). Empty, or not an
    /// email address: the form offers to copy the message instead.
    juce::String supportEmail;
};

/// The timeouts a build's transport uses: PluginConfig's, clamped. A zero or negative value
/// would otherwise mean JUCE's default or no limit at all.
struct TransportTimeouts {
    int connectMs = 0;
    int deadlineMs = 0;
};
TransportTimeouts transportTimeouts(const PluginConfig& config) noexcept;

/// A network host name without its domain: "MacBook-Pro.lan" is "MacBook-Pro". A name with a
/// space in it (one its owner typed) is kept whole.
std::string shortComputerName(const std::string& hostName);

/// thisComputer() without its name, which can be personal: the OS, the host, the plugin format
/// and the build's version. What feedback says about where it came from.
DeviceDetails thisBuild();

/// This computer as its owner and JUCE see it: its name (on a Mac, the one set in Sharing;
/// elsewhere the host name without its domain) and OS; the host and the plugin format where the
/// plugin build has juce_audio_processors (every plugin does); the build's version. Fields
/// JUCE cannot tell are empty.
DeviceDetails thisComputer();

/// Defined by the plugin. Called on the licence worker and on the message thread, possibly at
/// once: see the file comment.
PluginConfig pluginConfig();

} // namespace afterglow::juce_adapter
