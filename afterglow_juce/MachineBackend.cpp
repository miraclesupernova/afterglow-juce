// The controller's backend on this computer's real IO: the network, the licence folder, the
// machine's ID and clock, and the seller's migration hook. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {
namespace {

/// Storage when there is no licence folder (no home folder, or IDs that name none): every
/// read fails, so Licensing reports the file unreadable instead of pretending it is empty.
class NoStorage final : public Storage {
  public:
    StoredBlob read() override { return StoredBlob{StoredBlob::Status::Failed, {}}; }
    bool write(const std::string&) override { return false; }
    bool remove() override { return false; }
};

class NoLock final : public Lock {
  public:
    bool acquire(int) override { return false; }
    void release() override {}
};

/// The machine's fingerprint, with what the plugin's configuration adds: its own machine ID
/// (PluginConfig::machineId) and the computer's name as a fallback (allowNameFallback).
class ConfiguredFingerprint final : public Fingerprint {
  public:
    ConfiguredFingerprint(std::unique_ptr<Fingerprint> platform,
                          std::function<juce::String()> seller, bool byName)
        : platform_(std::move(platform)), seller_(std::move(seller)), byName_(byName) {}

    std::string_view platformName() const override { return platform_->platformName(); }
    std::optional<std::string> machineId() const override { return platform_->machineId(); }
    std::optional<std::string> sellerId() const override {
        if (!seller_) {
            return std::nullopt;
        }
        try {
            const juce::String id = seller_();
            return id.isEmpty() ? std::nullopt : std::optional<std::string>(id.toStdString());
        } catch (...) {
            return std::string(); // the seller's code failed: refused, not swapped (see machineId)
        }
    }
    std::optional<std::string> computerName() const override {
        if (!byName_) {
            return std::nullopt;
        }
        return juce::SystemStats::getComputerName().toStdString();
    }

  private:
    std::unique_ptr<Fingerprint> platform_;
    std::function<juce::String()> seller_;
    bool byName_ = false;
};

/// The backend on real IO: JuceTransport to the plugin's API, the licence file and its lock
/// in the machine's folder, and the machine's fingerprint and clock.
class MachineBackend final : public Backend {
  public:
    MachineBackend(PluginConfig config, MachinePorts machine)
        : transport_(config.apiBase), folder_(std::move(machine.folder)),
          fingerprint_(std::make_unique<ConfiguredFingerprint>(
              std::move(machine.fingerprint), config.machineId, config.allowNameFallback)),
          clock_(std::move(machine.clock)) {
        if (folder_) {
            storage_ = std::make_unique<platform::FileStorage>(*folder_);
            lock_ = std::make_unique<platform::FileLock>(platform::lockFile(*folder_));
        } else {
            storage_ = std::make_unique<NoStorage>();
            lock_ = std::make_unique<NoLock>();
        }
        offersTrial_ = config.offersTrial;
        buyUrl_ = config.buyUrl.trim().toStdString();
        findLegacy_ = std::move(config.findLicenseToMigrate);
        sink_ = std::move(config.onDiagnostic);
        const DeviceDetails computer = thisComputer(); // once: reading it takes system calls
        build_ = computer;
        build_.name.clear(); // the computer's name is personal: diagnostics never show it
        if (config.apiBase != juce::String(kProductionApiBase.data(), kProductionApiBase.size())) {
            apiBase_ = config.apiBase.toStdString();
        }
        if (!secureApiBase(config.apiBase)) {
            // A build pointed at plain HTTP would send its key, serials and credentials in
            // the clear. It is misconfigured: without a key it reports BAD_CONFIG at load,
            // and the transport sends nothing.
            config.api.publishableKey.clear();
            apiBase_ += " (refused: not HTTPS)";
        }
        const TransportTimeouts timeouts = transportTimeouts(config);
        transport_.setTimeoutMs(timeouts.connectMs);
        transport_.setDeadlineMs(timeouts.deadlineMs);
        recording_ = std::make_unique<RecordingTransport>(transport_, *clock_);
        if (config.sendDeviceDetails) {
            config.api.device = computer;
        } else {
            // A version is not personal, and the update check needs it.
            config.api.device.pluginVersion = computer.pluginVersion;
        }
        licensing_ = std::make_unique<Licensing>(
            std::move(config.api),
            LicensingPorts{*recording_, *storage_, *lock_, *clock_, *fingerprint_, entropy_});
    }

    Licensing& licensing() override { return *licensing_; }
    const Clock& clock() const override { return *clock_; }
    void cancel() override { transport_.cancel(); }
    void resume(int timeoutMs) override {
        transport_.setTimeoutMs(timeoutMs);
        transport_.setDeadlineMs(timeoutMs); // the shutdown's release: briefly, start to end
        transport_.reset();
    }
    bool offersTrial() const override { return offersTrial_; }
    std::string buyUrl() const override { return buyUrl_; }
    DiagnosticsFacts diagnosticsFacts() const override {
        DiagnosticsFacts f;
        f.build = build_;
        f.apiBase = apiBase_;
        f.calls = recording_->recent();
        if (folder_) {
            // The account's home, as the licence folder was found: a sandboxed host's $HOME
            // points into its container, and would leave the user name in the path.
            f.folder = withoutHome(*folder_, platform::realHome().value_or(std::string()));
            f.folderExists = juce::File(juce::String(*folder_)).isDirectory();
            f.fileExists = juce::File(juce::String(platform::licenseFile(*folder_))).existsAsFile();
        }
        return f;
    }
    std::uint64_t callsMade() const override { return recording_->made(); }
    std::function<void(const juce::String&)> diagnosticSink() const override { return sink_; }
    bool betaUpdates() const override { return folder_ && betaFile().existsAsFile(); }
    bool setBetaUpdates(bool on) override {
        if (!folder_) {
            return !on;
        }
        const juce::File f = betaFile();
        if (!on) {
            return !f.exists() || f.deleteFile();
        }
        // The licence folder is private: make it as FileStorage would if it isn't there yet
        // (not with std::filesystem, which on Windows reads a std::string in the code page).
        if (!platform::makeLicenseDirectory(*folder_)) {
            return false;
        }
        return f.existsAsFile() || f.replaceWithText("1\n");
    }
    std::string skippedVersion() const override {
        if (!folder_) {
            return {};
        }
        // A version as the server writes one; anything else in the file skips nothing.
        const auto v = skipFile().loadFileAsString().trim().toStdString();
        return v.size() <= 64 && v.find_first_of(" \t\r\n") == std::string::npos ? v
                                                                                 : std::string();
    }
    bool setSkippedVersion(const std::string& version) override {
        if (!folder_ || !platform::makeLicenseDirectory(*folder_)) {
            return false;
        }
        return skipFile().replaceWithText(juce::String(version) + "\n");
    }
    std::unique_ptr<InstallerFetch> installerFetch() override { return makeInstallerFetch(); }
    juce::File downloadsFolder() const override {
        // The account's home: a sandboxed host's $HOME points into its container.
        const auto home = platform::realHome();
        const juce::File base = home
                                    ? juce::File(juce::String::fromUTF8(home->c_str()))
                                    : juce::File::getSpecialLocation(juce::File::userHomeDirectory);
        return installerFolder(base,
                               juce::File::getSpecialLocation(juce::File::userDesktopDirectory));
    }
    LegacyLicense legacyLicense() override {
        if (!findLegacy_) {
            return LegacyLicense::none();
        }
        try {
            return findLegacy_();
        } catch (...) { // the seller's code: whatever it throws, there is nothing to send
            return LegacyLicense::none();
        }
    }
    // No licence folder, no licence to keep: nothing to migrate into.
    bool migrationSettled() const override { return !folder_ || migratedFile().existsAsFile(); }
    void settleMigration() override {
        if (folder_ && platform::makeLicenseDirectory(*folder_)) {
            migratedFile().replaceWithText(
                "1\n"); // best effort: unsaved, the next start asks again
        }
    }

  private:
    juce::File betaFile() const {
        return juce::File(juce::String(*folder_)).getChildFile("beta-updates");
    }
    juce::File skipFile() const {
        return juce::File(juce::String(*folder_)).getChildFile("skipped-update");
    }
    juce::File migratedFile() const {
        return juce::File(juce::String(*folder_)).getChildFile("migration-settled");
    }

    JuceTransport transport_;
    std::unique_ptr<RecordingTransport> recording_;
    DeviceDetails build_;
    std::string apiBase_;
    std::function<void(const juce::String&)> sink_;
    bool offersTrial_ = true;
    std::string buyUrl_;
    std::function<LegacyLicense()> findLegacy_;
    std::optional<std::string> folder_;
    std::unique_ptr<Fingerprint> fingerprint_;
    std::unique_ptr<Clock> clock_;
    std::unique_ptr<Storage> storage_;
    std::unique_ptr<Lock> lock_;
    platform::SystemEntropy entropy_;
    std::unique_ptr<Licensing> licensing_;
};

} // namespace

TransportTimeouts transportTimeouts(const PluginConfig& config) noexcept {
    TransportTimeouts t;
    t.connectMs = std::clamp(config.connectTimeoutMs, 1'000, 60'000);
    t.deadlineMs = std::clamp(config.requestDeadlineMs, 1'000, 120'000);
    return t;
}

MachinePorts thisMachine(const PluginConfig& config) {
    MachinePorts m;
    m.folder = platform::licenseDirectory(config.api.accountId, config.api.productId);
    m.fingerprint = std::make_unique<platform::PlatformFingerprint>();
    m.clock = std::make_unique<platform::SystemClock>();
    return m;
}

std::unique_ptr<Backend> makeBackend(PluginConfig config, MachinePorts machine) {
    return std::make_unique<MachineBackend>(std::move(config), std::move(machine));
}

} // namespace afterglow::juce_adapter
