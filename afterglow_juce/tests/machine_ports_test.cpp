// makeBackend on given machine ports: the licence folder, the machine ID and the clock it is
// given, and nothing else.
#include "juce_harness.hpp"

#include <afterglow/fingerprint.hpp>
#include <afterglow/platform/machine_id.hpp>
#include <afterglow/platform/paths.hpp>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <stdexcept>
#include <vector>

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
    c.api.accountId = "acc_ports";
    c.api.productId = "prd_ports";
    c.api.publishableKey = "agpk_test_ports";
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
    CHECK(m.folder == afterglow::platform::licenseDirectory("acc_ports", "prd_ports"));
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
    CHECK(throwing->legacyLicense().kind() ==
          afterglow::juce_adapter::LegacyLicense::Kind::Nothing);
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
    CHECK(LegacyLicense::file(juce::MemoryBlock()).kind() == LegacyLicense::Kind::Nothing);
    CHECK(LegacyLicense::key("  ").kind() == LegacyLicense::Kind::Nothing);
    CHECK(LegacyLicense::key(" OLD-1 ").data() == "OLD-1");
}

// What the machine backend tells diagnostics: the folder with the home folder as "~", never the
// computer's name, the API only when it isn't production, and the seller's log.
TEST_CASE("makeBackend's diagnostics facts") {
    const auto real = afterglow::platform::realHome();
    REQUIRE(real);
    const juce::File home{juce::String(*real)};
    const juce::File folder = home.getChildFile(".afterglow-diagnostics-test-never-made");
    // A sandboxed host's home points into its container: "~" stands for the account's home.
    // JUCE reads $HOME on Linux, so there a wrong lookup fails here; macOS asks the system.
#if !JUCE_WINDOWS
    const juce::String savedHome = juce::SystemStats::getEnvironmentVariable("HOME", {});
    ::setenv("HOME", "/private/tmp/afterglow-sandbox-home", 1);
#endif
    REQUIRE_FALSE(folder.exists());
    auto config = seller();
    int logged = 0;
    config.onDiagnostic = [&logged](const juce::String&) { ++logged; };
    MachinePorts m = noFolder();
    m.folder = folder.getFullPathName().toStdString();
    auto backend = afterglow::juce_adapter::makeBackend(config, std::move(m));
    const auto f = backend->diagnosticsFacts();
#if !JUCE_WINDOWS
    ::setenv("HOME", savedHome.toRawUTF8(), 1);
#endif
    CHECK(f.folder ==
          "~" + folder.getFullPathName().substring(home.getFullPathName().length()).toStdString());
    CHECK_FALSE(f.folderExists);
    CHECK_FALSE(f.fileExists);
    CHECK(f.build.name.empty());
    CHECK(f.apiBase == "http://127.0.0.1:9");
    CHECK(f.calls.empty());
    CHECK(backend->callsMade() == 0);
    auto sink = backend->diagnosticSink();
    REQUIRE(sink);
    sink("line");
    CHECK(logged == 1);
    CHECK_FALSE(folder.exists()); // reading the facts made nothing

    config.apiBase =
        juce::String(afterglow::kProductionApiBase.data(), afterglow::kProductionApiBase.size());
    CHECK(afterglow::juce_adapter::makeBackend(config, noFolder())
              ->diagnosticsFacts()
              .apiBase.empty());
}

TEST_CASE("transportTimeouts clamps the build's timeouts") {
    using afterglow::juce_adapter::transportTimeouts;
    PluginConfig c;
    CHECK(transportTimeouts(c).connectMs == 10'000);
    CHECK(transportTimeouts(c).deadlineMs == 30'000);
    for (const auto& [connect, deadline, wantConnect, wantDeadline] :
         std::vector<std::array<int, 4>>{{0, 0, 1'000, 1'000},
                                         {-1, -1, 1'000, 1'000},
                                         {90'000, 500'000, 60'000, 120'000},
                                         {20'000, 5'000, 20'000, 5'000},
                                         {2'500, 7'000, 2'500, 7'000}}) {
        INFO(connect << " " << deadline);
        c.connectTimeoutMs = connect;
        c.requestDeadlineMs = deadline;
        CHECK(transportTimeouts(c).connectMs == wantConnect);
        CHECK(transportTimeouts(c).deadlineMs == wantDeadline);
    }
}

// The build's deadline reaches the machine backend's transport: a server that takes the
// connection and never answers gives up at it, not at the 30 second default.
TEST_CASE("makeBackend uses the build's request deadline") {
    juce::StreamingSocket silent; // listens; the system accepts connections, nobody answers
    REQUIRE(silent.createListener(0, "127.0.0.1"));
    afterglow::test::FakeClock clock{1'800'000'000};
    afterglow::test::FakeApi api{clock};
    PluginConfig c;
    c.api = api.config();
    c.apiBase = "http://127.0.0.1:" + juce::String(silent.getBoundPort());
    c.requestDeadlineMs = 1'000;
    auto backend = afterglow::juce_adapter::makeBackend(c, noFolder());
    const auto t0 = juce::Time::getMillisecondCounter();
    const auto out = backend->licensing().activate("SERIAL-1", 0);
    CHECK(juce::Time::getMillisecondCounter() - t0 < 5'000);
    CHECK(out.kind == afterglow::Outcome::Kind::Unreachable);
}

#if JUCE_MAC || JUCE_IOS
// On Apple the connection timeout is NSURLSession's idle timeout: a server that takes the
// connection and sends nothing ends the request at it, well before the deadline. (Elsewhere
// it bounds the connect alone, which this server completes.)
TEST_CASE("makeBackend uses the build's connection timeout") {
    juce::StreamingSocket silent;
    REQUIRE(silent.createListener(0, "127.0.0.1"));
    afterglow::test::FakeClock clock{1'800'000'000};
    afterglow::test::FakeApi api{clock};
    PluginConfig c;
    c.api = api.config();
    c.apiBase = "http://127.0.0.1:" + juce::String(silent.getBoundPort());
    c.connectTimeoutMs = 1'000;
    c.requestDeadlineMs = 60'000;
    auto backend = afterglow::juce_adapter::makeBackend(c, noFolder());
    const auto t0 = juce::Time::getMillisecondCounter();
    CHECK(backend->licensing().activate("SERIAL-1", 0).kind ==
          afterglow::Outcome::Kind::Unreachable);
    CHECK(juce::Time::getMillisecondCounter() - t0 < 5'000);
}
#endif

// PluginConfig::machineId and allowNameFallback reach the device ID through the machine
// backend: the seller's ID replaces the platform's, a failing resolver leaves no ID, and the
// computer's name stands in only when allowed and the platform has no usable ID.
TEST_CASE("makeBackend identifies the computer as the build says") {
    afterglow::test::FakeClock clock{1'800'000'000};
    const afterglow::test::FakeApi api{clock};
    const auto device = [&api](std::function<juce::String()> resolver, bool byName,
                               std::unique_ptr<afterglow::Fingerprint> platform) {
        PluginConfig c = seller();
        c.api = api.config(); // valid: a build that isn't has no device ID at all
        c.machineId = std::move(resolver);
        c.allowNameFallback = byName;
        MachinePorts m;
        m.fingerprint = std::move(platform);
        m.clock = std::make_unique<FixedClock>();
        return afterglow::juce_adapter::makeBackend(c, std::move(m))->licensing().describeDevice();
    };
    const std::string account = api.config().accountId;
    using Basis = afterglow::DeviceIdentity::Basis;

    // The default: the platform's.
    auto d = device({}, false, std::make_unique<OtherMachine>());
    CHECK(d.basis == Basis::Platform);
    CHECK(d.deviceId ==
          afterglow::deviceId(account, "macos", "AAAAAAAA-2AA0-55E6-B075-826AA025D533"));
    // An empty answer: the platform's, as documented.
    d = device([] { return juce::String(); }, false, std::make_unique<OtherMachine>());
    CHECK(d.basis == Basis::Platform);
    // The seller's own.
    d = device([] { return juce::String("studio-license-7f3a9c21"); }, false,
               std::make_unique<OtherMachine>());
    CHECK(d.basis == Basis::Seller);
    CHECK(d.deviceId == afterglow::sellerDeviceId(account, "macos", "studio-license-7f3a9c21"));
    // A resolver that throws: no ID, rather than the platform's.
    d = device([]() -> juce::String { throw std::runtime_error("keychain locked"); }, false,
               std::make_unique<OtherMachine>());
    CHECK(d.basis == Basis::Seller);
    CHECK(d.deviceId.empty());
    CHECK(d.problem == afterglow::DeviceIdentity::Problem::Unusable);

    // No platform ID: refused unless the name is allowed.
    class NoMachine final : public afterglow::Fingerprint {
      public:
        std::string_view platformName() const override { return afterglow::platform::kMacOS; }
        std::optional<std::string> machineId() const override { return std::nullopt; }
    };
    d = device({}, false, std::make_unique<NoMachine>());
    CHECK(d.deviceId.empty());
    CHECK(d.problem == afterglow::DeviceIdentity::Problem::NoMachineId);
    d = device({}, true, std::make_unique<NoMachine>());
    const auto byName = afterglow::nameDeviceId(account, "macos",
                                                juce::SystemStats::getComputerName().toStdString());
    if (byName) { // a computer named localhost (some CI runners) has no name to go by
        CHECK(d.basis == Basis::ComputerName);
        CHECK(d.deviceId == *byName);
    } else {
        CHECK(d.deviceId.empty());
    }
    // Allowed, but the platform's ID works: the platform's.
    d = device({}, true, std::make_unique<OtherMachine>());
    CHECK(d.basis == Basis::Platform);
}

TEST_CASE("an API base is HTTPS, or this computer itself") {
    using afterglow::juce_adapter::secureApiBase;
    for (const char* ok :
         {"https://api.afterglow.audio", "HTTPS://api.example.com", "https://localhost:8443",
          "http://127.0.0.1", "http://127.0.0.1:8080", "http://localhost:3000",
          "http://LOCALHOST:3000", "http://[::1]:8080", "http://localhost/api"}) {
        INFO(ok);
        CHECK(secureApiBase(ok));
    }
    for (const char* no :
         {"http://api.afterglow.audio", "http://example.com", "http://localhost.example.com",
          "http://127.0.0.1.example.com", "http://localhost@example.com",
          "http://localhost:80@example.com", "http://127.0.0.10", "http://192.168.1.10:8080",
          "ftp://127.0.0.1", "api.afterglow.audio", "//api.afterglow.audio", ""}) {
        INFO(no);
        CHECK_FALSE(secureApiBase(no));
    }
}

// A build pointed at plain HTTP is the seller's mistake: it says so at load, and nothing
// (a key, a serial) leaves the computer.
TEST_CASE("a build with a plain HTTP API base is misconfigured, and sends nothing") {
    juce::StreamingSocket listener; // would receive whatever was sent
    REQUIRE(listener.createListener(0, "127.0.0.1"));
    PluginConfig c = seller();
    c.api.keys.push_back(afterglow::PublicKey{"key_1", {}});
    // This computer by a name that is not loopback's: plain HTTP to it is refused.
    c.apiBase = "http://localhost.:" + juce::String(listener.getBoundPort());
    auto backend = afterglow::juce_adapter::makeBackend(c, noFolder());
    const auto loaded = backend->licensing().load(0);
    CHECK(loaded.kind == afterglow::Outcome::Kind::Failed);
    CHECK(loaded.code == afterglow::outcome::kBadConfig);
    CHECK(backend->licensing().activate("SERIAL-1", 0).code == afterglow::outcome::kBadConfig);
    CHECK(backend->callsMade() == 0);
    CHECK(juce::String(backend->diagnosticsFacts().apiBase).endsWith("(refused: not HTTPS)"));
    afterglow::juce_adapter::JuceTransport transport(c.apiBase);
    afterglow::HttpRequest request;
    request.method = "POST";
    request.path = "/v1/client/activations";
    request.body = "{}";
    CHECK(transport.send(request).status == 0);
    CHECK(listener.waitUntilReady(true, 200) == 0); // no connection was made

    // The same build over loopback, or HTTPS, is configured.
    c.apiBase = "http://127.0.0.1:9";
    CHECK(afterglow::juce_adapter::makeBackend(c, noFolder())->licensing().load(0).code !=
          afterglow::outcome::kBadConfig);
}
