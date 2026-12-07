/// @file Backend.h
/// The ports a LicenseController runs on: Licensing on real IO in a plugin (makeBackend()), or
/// a test's own.
#pragma once

#include "UpdateDownload.h"

#include <afterglow/licensing.hpp>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace afterglow::juce_adapter {

class JuceTransport;

/// The ports a controller runs on. The production one is built from pluginConfig(); tests
/// pass their own.
struct Backend {
    virtual ~Backend() = default;
    virtual Licensing& licensing() = 0;
    /// The wall clock Licensing runs on, so the worker sleeps until its nextTickUnix().
    virtual const Clock& clock() const = 0;
    /// Aborts the request in flight and refuses new ones (shutdown). Any thread.
    virtual void cancel() {}
    /// Accepts requests again, with this connection timeout (the shutdown release).
    virtual void resume(int timeoutMs) { (void)timeoutMs; }
    /// Whether the customer opted in to beta updates on this computer, kept beside the licence
    /// file so every format of the plugin shares it. Worker thread.
    virtual bool betaUpdates() const { return false; }
    /// Remembers the opt-in. Returns false if it could not be saved. Worker thread.
    virtual bool setBetaUpdates(bool on) { return !on; }
    /// The update version the customer chose to skip on this computer, kept beside the
    /// licence file; empty for none. Worker thread.
    virtual std::string skippedVersion() const { return {}; }
    /// Remembers it. Returns false if it could not be saved. Worker thread.
    virtual bool setSkippedVersion(const std::string& version) { return version.empty(); }
    /// How an update's installer is fetched, and the folder it is saved in. Without either
    /// (as by default), the screens offer the portal page only. Worker thread, at the start.
    virtual std::unique_ptr<InstallerFetch> installerFetch() { return nullptr; }
    virtual juce::File downloadsFolder() const { return {}; }
    /// PluginConfig::offersTrial: the product has a trial to offer.
    virtual bool offersTrial() const { return true; }
    /// PluginConfig::buyUrl, as the build gave it.
    virtual std::string buyUrl() const { return {}; }
    /// What an earlier version left on this computer (PluginConfig::findLicenseToMigrate),
    /// or none. Worker thread.
    virtual LegacyLicense legacyLicense() { return LegacyLicense::none(); }
    /// Whether migration is settled on this computer: it had a definite answer, or
    /// an Afterglow licence was held here. Kept beside the licence file, so every format
    /// shares it and a deactivation doesn't bring the old licence back. Worker thread.
    virtual bool migrationSettled() const { return true; }
    /// Records that migration is settled. Worker thread.
    virtual void settleMigration() {}
    /// The build, the licence folder and the recent calls, for diagnostics. May read
    /// the folder; writes nothing. Worker thread.
    virtual DiagnosticsFacts diagnosticsFacts() const { return {}; }
    /// How many server calls this run made: a new one means the diagnostics are out of date.
    virtual std::uint64_t callsMade() const { return 0; }
    /// PluginConfig::onDiagnostic, or empty.
    virtual std::function<void(const juce::String&)> diagnosticSink() const { return {}; }
};

/// What diagnostics show, gathered by the worker for each View.
struct Diagnostics {
    DiagnosticsFacts facts;
    DeviceIdentity device;         ///< Licensing::describeDevice(), at the start.
    ApiConfig config;              ///< The seller's IDs, the key's mode and the trusted key IDs.
    bool migrationSettled = false; ///< Backend::migrationSettled().
    bool unsaved = false;          ///< Licensing::unsaved().
    std::string storageFailure;    ///< The last FILE_UNREADABLE or FILE_NOT_SAVED; empty if none.
    std::int64_t storageFailureAtUnix = 0;
    int utcOffsetSeconds = 0; ///< This computer's time zone when the View was made.
};

/// The machine a backend runs on: its licence folder, its ID and its clock.
struct MachinePorts {
    std::optional<std::string> folder;        ///< None: no licence file can be kept here.
    std::unique_ptr<Fingerprint> fingerprint; ///< The machine ID.
    std::unique_ptr<Clock> clock;             ///< The wall clock.
};

/// This machine for a seller: the licence folder for the account's product (paths.hpp), the
/// platform's machine ID and the system clock. No IO until the backend uses them.
MachinePorts thisMachine(const PluginConfig& config);

/// The backend on real IO: JuceTransport to config.apiBase, the licence file and its lock in
/// machine.folder, the machine's fingerprint and clock. Call it on the worker (the factory).
std::unique_ptr<Backend> makeBackend(PluginConfig config, MachinePorts machine);

} // namespace afterglow::juce_adapter
