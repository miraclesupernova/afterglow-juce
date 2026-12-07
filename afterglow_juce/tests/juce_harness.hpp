/// @file juce_harness.hpp
/// A controller backend on the core's fake API, and a way to wait for the message thread.
#pragma once

#include "fake_api.hpp"

#include <afterglow_juce/afterglow_juce.h>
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
        : clock_(clock), storage_(std::move(file)), fingerprint_(kMachineA),
          licensing_(std::move(config),
                     LicensingPorts{transport, storage_, lock_, clock_, fingerprint_, entropy_}) {}

    Licensing& licensing() override { return licensing_; }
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
    bool setBetaUpdates(bool on) override {
        if (!saves) {
            return false;
        }
        beta = on;
        return true;
    }

    juce_adapter::LegacyLicense legacyLicense() override {
        ++legacyAsked;
        return legacy ? legacy() : juce_adapter::LegacyLicense::none();
    }
    bool migrationSettled() const override { return settled; }
    void settleMigration() override { settled = true; }

    /// PluginConfig::findLicenseToMigrate; none when empty.
    std::function<juce_adapter::LegacyLicense()> legacy;
    std::atomic<int> legacyAsked{0};
    /// The migration marker beside the licence file. True by default: tests about migration
    /// start it false.
    std::atomic<bool> settled{true};
    std::atomic<bool> beta{false}; ///< The stored opt-in.
    std::atomic<bool> trial{true}; ///< PluginConfig::offersTrial.
    std::atomic<bool> saves{true}; ///< false: saving the opt-in fails.
    std::atomic<int> cancels{0};
    std::atomic<int> resumedWith{0};
    std::function<void()> onCancel;

  private:
    Clock& clock_;
    MemoryStorage storage_;
    FakeLock lock_;
    FakeFingerprint fingerprint_;
    CountingEntropy entropy_;
    Licensing licensing_;
};

} // namespace afterglow::test
