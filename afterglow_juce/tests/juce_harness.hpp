/// @file juce_harness.hpp
/// A controller backend on the core's fake API, and a way to wait for the message thread.
#pragma once

#include "fake_api.hpp"

#include <afterglow_juce/afterglow_juce.h>
#include <cstdlib>
#include <functional>

namespace afterglow::test {

/// Runs the message loop until done() or the timeout. Returns done().
inline bool waitFor(const std::function<bool()>& done, int timeoutMs = 5'000) {
    const auto until = juce::Time::getMillisecondCounter() + static_cast<juce::uint32>(timeoutMs);
    while (!done() && juce::Time::getMillisecondCounter() < until) {
        juce::MessageManager::getInstance()->runDispatchLoopUntil(5);
    }
    return done();
}

/// The fake API's config as a plugin build sends it: with its version, as JUCE builds do
/// (JucePlugin_VersionString), which the update check needs.
inline ApiConfig pluginConfig(const FakeApi& api) {
    ApiConfig c = api.config();
    c.device.pluginVersion = "1.3.0";
    return c;
}

/// Licensing on the fake API, as one plugin binary on one machine.
class FakeBackend final : public juce_adapter::Backend {
  public:
    FakeBackend(FakeApi& api, Clock& clock, Transport& transport,
                std::shared_ptr<SharedFile> file = std::make_shared<SharedFile>())
        : FakeBackend(pluginConfig(api), clock, transport, std::move(file)) {}
    /// With a configuration of the test's own, such as a misconfigured build's.
    FakeBackend(ApiConfig config, Clock& clock, Transport& transport,
                std::shared_ptr<SharedFile> file)
        : clock_(clock), recording_(transport, clock), storage_(std::move(file)),
          fingerprint_(kMachineA),
          licensing_(std::move(config),
                     LicensingPorts{recording_, storage_, lock_, clock_, fingerprint_, entropy_}) {}

    Licensing& licensing() override { return licensing_; }
    FakeFingerprint& fingerprint() { return fingerprint_; }
    const Clock& clock() const override { return clock_; }
    void cancel() override {
        ++cancels;
        if (onCancel) {
            onCancel();
        }
    }
    void resume(int timeoutMs) override { resumedWith = timeoutMs; }
    bool betaUpdates() const override { return beta; }
    bool offersTrial() const override { return trial; }
    std::string buyUrl() const override { return buy; }
    bool setBetaUpdates(bool on) override {
        if (!saves) {
            return false;
        }
        beta = on;
        return true;
    }

    std::string skippedVersion() const override { return skipped; }
    bool setSkippedVersion(const std::string& version) override {
        if (!saves) {
            return false;
        }
        skipped = version;
        return true;
    }
    std::unique_ptr<juce_adapter::InstallerFetch> installerFetch() override {
        return std::move(fetch);
    }
    juce::File downloadsFolder() const override { return downloads; }

    juce_adapter::LegacyLicense legacyLicense() override {
        ++legacyAsked;
        return legacy ? legacy() : juce_adapter::LegacyLicense::none();
    }
    bool migrationSettled() const override { return settled; }
    juce_adapter::DiagnosticsFacts diagnosticsFacts() const override {
        juce_adapter::DiagnosticsFacts f = facts;
        f.calls = recording_.recent();
        return f;
    }
    std::uint64_t callsMade() const override {
        if (onLook) {
            onLook();
        }
        return recording_.made();
    }
    std::function<void(const juce::String&)> diagnosticSink() const override { return sink; }

    /// What diagnosticsFacts() reports besides the calls.
    juce_adapter::DiagnosticsFacts facts;
    /// PluginConfig::onDiagnostic.
    std::function<void(const juce::String&)> sink;
    void settleMigration() override { settled = true; }

    /// PluginConfig::findLicenseToMigrate; none when empty.
    std::function<juce_adapter::LegacyLicense()> legacy;
    std::atomic<int> legacyAsked{0};
    /// The migration marker beside the licence file. True by default: tests about migration
    /// start it false.
    std::atomic<bool> settled{true};
    std::atomic<bool> beta{false}; ///< The stored opt-in.
    std::atomic<bool> trial{true}; ///< PluginConfig::offersTrial.
    std::string buy;               ///< PluginConfig::buyUrl; set before the controller starts.
    std::atomic<bool> saves{true}; ///< false: saving the opt-in or the skip fails.
    std::string skipped;           ///< The stored skipped version; worker once started.
    /// How installers are fetched, and where they go; none: the portal only. Set before start.
    std::unique_ptr<juce_adapter::InstallerFetch> fetch;
    juce::File downloads;
    std::atomic<int> cancels{0};
    std::atomic<int> resumedWith{0};
    std::function<void()> onCancel;
    std::function<void()> onLook; ///< On the worker, each time round its loop. Set before start.

  private:
    Clock& clock_;
    juce_adapter::detail::RecordingTransport recording_;
    MemoryStorage storage_;
    FakeLock lock_;
    FakeFingerprint fingerprint_;
    CountingEntropy entropy_;
    Licensing licensing_;
};

/// With AFTERGLOW_SNAPSHOT_DIR set, writes the component there as a PNG, for a person to look
/// at.
inline void snapshot(juce::Component& c, const char* name) {
    const char* dir = std::getenv("AFTERGLOW_SNAPSHOT_DIR");
    if (dir == nullptr) {
        return;
    }
    const auto image = c.createComponentSnapshot(c.getLocalBounds(), true, 2.0F);
    juce::FileOutputStream out(juce::File(dir).getChildFile(juce::String(name) + ".png"));
    out.setPosition(0);
    out.truncate();
    juce::PNGImageFormat().writeImageToStream(image, out);
}

} // namespace afterglow::test
