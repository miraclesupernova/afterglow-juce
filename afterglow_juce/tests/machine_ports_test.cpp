// makeBackend on given machine ports: the licence folder, the machine ID and the clock it is
// given, and nothing else.
#include "juce_harness.hpp"

#include <afterglow/fingerprint.hpp>
#include <afterglow/platform/machine_id.hpp>
#include <afterglow/platform/paths.hpp>
#include <catch2/catch_test_macros.hpp>
#include <stdexcept>

using afterglow::juce_adapter::MachinePorts;
using afterglow::juce_adapter::PluginConfig;

namespace {

class FixedClock final : public afterglow::Clock {
  public:
    std::int64_t nowUnixSeconds() const override { return 1'800'000'000; }
};

class OtherMachine final : public afterglow::Fingerprint {
  public:
    std::string_view platformName() const override { return afterglow::platform::kMacOS; }
    std::optional<std::string> machineId() const override {
        return "AAAAAAAA-2AA0-55E6-B075-826AA025D533";
    }
};

PluginConfig seller() {
    PluginConfig c;
    c.api.accountId = "acc_hooks";
    c.api.productId = "prd_hooks";
    c.api.publishableKey = "agpk_test_hooks";
    c.apiBase = "http://127.0.0.1:9"; // nothing listens: no request may leave this test
    return c;
}

// A machine with no licence folder (nothing kept on this computer), another machine's ID and
// a fixed clock. makeBackend needs both ports: a null one is undefined behaviour.
MachinePorts noFolder() {
    MachinePorts m;
    m.fingerprint = std::make_unique<OtherMachine>();
    m.clock = std::make_unique<FixedClock>();
    return m;
}

} // namespace

TEST_CASE("thisMachine: the product's licence folder, the platform's ID and clock") {
    const auto m = afterglow::juce_adapter::thisMachine(seller());
    CHECK(m.folder == afterglow::platform::licenseDirectory("acc_hooks", "prd_hooks"));
    REQUIRE(m.fingerprint);
    CHECK(m.fingerprint->platformName() ==
          afterglow::platform::PlatformFingerprint().platformName());
    REQUIRE(m.clock);
}

TEST_CASE("makeBackend runs on the machine ports it is given") {
    const juce::TemporaryFile dir;
    const juce::File folder = dir.getFile();
    MachinePorts m;
    m.folder = folder.getFullPathName().toStdString();
    m.fingerprint = std::make_unique<OtherMachine>();
    m.clock = std::make_unique<FixedClock>();
    auto backend = afterglow::juce_adapter::makeBackend(seller(), std::move(m));

    CHECK(backend->clock().nowUnixSeconds() == 1'800'000'000);
    // The beta preference lives beside the licence file: in the folder given.
    CHECK_FALSE(backend->betaUpdates());
    REQUIRE(backend->setBetaUpdates(true));
    CHECK(folder.getChildFile("beta-updates").existsAsFile());
    CHECK(backend->betaUpdates());
    // No licence file there: the load finds none, without a request.
    backend->licensing().load(0);
    CHECK(backend->licensing().snapshot().state != afterglow::LicenseState::Licensed);
    folder.deleteRecursively();
}

// PluginConfig::offersTrial reaches the screen through the machine backend, not only the
// tests' FakeBackend: a product sold without a trial shows no trial button.
TEST_CASE("makeBackend carries the build's offersTrial to the screen") {
    for (const bool offered : {true, false}) {
        INFO("offersTrial " << offered);
        auto config = seller();
        config.offersTrial = offered;
        CHECK(afterglow::juce_adapter::makeBackend(config, noFolder())->offersTrial() == offered);
        afterglow::juce_adapter::LicenseController controller(
            [config] { return afterglow::juce_adapter::makeBackend(config, noFolder()); });
        controller.start();
        REQUIRE(afterglow::test::waitFor([&] {
            return controller.view().snapshot.state == afterglow::LicenseState::Unlicensed;
        }));
        CHECK(controller.view().trialOffered == offered);
    }
}

// The migration marker lives beside the licence file, so every format shares it; the seller's
// hook is called through the machine backend, and whatever it throws counts as nothing found.
TEST_CASE("makeBackend keeps the migration marker and guards the seller's hook") {
    const juce::TemporaryFile dir;
    const juce::File folder = dir.getFile();
    auto config = seller();
    config.findLicenseToMigrate = [] {
        return afterglow::juce_adapter::LegacyLicense::key("OLD-1");
    };
    MachinePorts m;
    m.folder = folder.getFullPathName().toStdString();
    m.fingerprint = std::make_unique<OtherMachine>();
    m.clock = std::make_unique<FixedClock>();
    auto backend = afterglow::juce_adapter::makeBackend(config, std::move(m));
    CHECK(backend->legacyLicense().data() == "OLD-1");
    CHECK_FALSE(backend->migrationSettled());
    backend->settleMigration();
    CHECK(folder.getChildFile("migration-settled").existsAsFile());
    CHECK(backend->migrationSettled());
    folder.deleteRecursively();

    config.findLicenseToMigrate = []() -> afterglow::juce_adapter::LegacyLicense {
        throw std::runtime_error("the old licence's folder is gone");
    };
    auto throwing = afterglow::juce_adapter::makeBackend(config, noFolder());
    CHECK(throwing->legacyLicense().kind() == afterglow::juce_adapter::LegacyLicense::Kind::None);
    CHECK(throwing->migrationSettled()); // no licence folder: nothing to migrate into
}

TEST_CASE("LegacyLicense keeps a file byte for byte, and empty is nothing") {
    using afterglow::juce_adapter::LegacyLicense;
    const std::string raw("\xef\xbb\xbf"
                          "a\r\n\0\xff",
                          8);
    const auto file = LegacyLicense::file(juce::MemoryBlock(raw.data(), raw.size()));
    CHECK(file.kind() == LegacyLicense::Kind::File);
    CHECK(file.data() == raw);
    CHECK(LegacyLicense::file(juce::MemoryBlock()).kind() == LegacyLicense::Kind::None);
    CHECK(LegacyLicense::key("  ").kind() == LegacyLicense::Kind::None);
    CHECK(LegacyLicense::key(" OLD-1 ").data() == "OLD-1");
}
