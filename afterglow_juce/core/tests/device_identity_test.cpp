// describeDevice: how this computer is identified, for diagnostics; never the machine ID.
#include "afterglow/fingerprint.hpp"
#include "afterglow/licensing.hpp"
#include "machine.hpp"

#include <catch2/catch_test_macros.hpp>

using afterglow::DeviceIdentity;
using afterglow::Licensing;
using afterglow::LicensingPorts;
using namespace afterglow::test;

namespace {
DeviceIdentity describe(std::optional<std::string> machineId, bool badAccount = false) {
    FakeClock clock{kStart};
    FakeApi api{clock};
    MemoryStorage storage(std::make_shared<SharedFile>());
    FakeLock lock;
    FakeFingerprint fingerprint(std::move(machineId));
    CountingEntropy entropy;
    auto config = api.config();
    if (badAccount) {
        config.accountId = "not an account";
    }
    const Licensing l(config, LicensingPorts{api, storage, lock, clock, fingerprint, entropy});
    return l.describeDevice();
}
} // namespace

TEST_CASE("describeDevice: the device ID and where it came from, never the machine ID",
          "[licensing][diagnostics]") {
    const auto d = describe(std::string(kMachineA));
    CHECK(d.problem == DeviceIdentity::Problem::None);
    CHECK(d.deviceId == deviceIdFor(kMachineA));
    CHECK(d.platform == "macos");
    CHECK(d.source == "IOPlatformUUID");
    CHECK(d.spec == 1);
    CHECK(d.deviceId.find("65F50900") == std::string::npos);
}

TEST_CASE("describeDevice: why there is no device ID", "[licensing][diagnostics]") {
    CHECK(describe(std::nullopt).problem == DeviceIdentity::Problem::NoMachineId);
    const auto placeholder = describe(std::string("03000200-0400-0500-0006-000700080009"));
    CHECK(placeholder.problem == DeviceIdentity::Problem::Unusable);
    CHECK(placeholder.deviceId.empty());
    CHECK(describe(std::string("not hex")).problem == DeviceIdentity::Problem::Unusable);
    // A good machine ID, but a build with no valid account: the build is at fault.
    const auto bad = describe(std::string(kMachineA), true);
    CHECK(bad.problem == DeviceIdentity::Problem::BadConfig);
    CHECK(bad.deviceId.empty());
    CHECK(bad.source == "IOPlatformUUID");
}

TEST_CASE("machineIdSource names each platform's source", "[fingerprint][diagnostics]") {
    CHECK(afterglow::machineIdSource("macos") == "IOPlatformUUID");
    CHECK(afterglow::machineIdSource("windows") == "MachineGuid");
    CHECK(afterglow::machineIdSource("linux") == "/etc/machine-id");
    CHECK(afterglow::machineIdSource("ios").empty());
}
