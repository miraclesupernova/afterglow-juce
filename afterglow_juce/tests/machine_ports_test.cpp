// makeBackend on given machine ports: the licence folder, the machine ID and the clock it is
// given, and nothing else.
#include "juce_harness.hpp"

#include <afterglow/fingerprint.hpp>
#include <afterglow/platform/machine_id.hpp>
#include <afterglow/platform/paths.hpp>
#include <catch2/catch_test_macros.hpp>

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
