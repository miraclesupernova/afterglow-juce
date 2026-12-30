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
constexpr auto kAccount = "acc_01jdq8m5x3t0b6s8m4w2c9v7ra"; // FakeApi's

DeviceIdentity describe(std::optional<std::string> machineId, bool badAccount = false,
                        std::optional<std::string> seller = std::nullopt,
                        std::optional<std::string> name = std::nullopt) {
    FakeClock clock{kStart};
    FakeApi api{clock};
    MemoryStorage storage(std::make_shared<SharedFile>());
    FakeLock lock;
    FakeFingerprint fingerprint(std::move(machineId));
    fingerprint.seller = std::move(seller);
    fingerprint.name = std::move(name);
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
    CHECK(d.problem == DeviceIdentity::Problem::NoProblem);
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

TEST_CASE("describeDevice: the seller's own ID replaces the platform's",
          "[licensing][diagnostics]") {
    constexpr auto kSeller = "studio-license-7f3a9c21";
    const auto d = describe(std::string(kMachineA), false, kSeller);
    CHECK(d.basis == DeviceIdentity::Basis::Seller);
    CHECK(d.problem == DeviceIdentity::Problem::NoProblem);
    CHECK(d.deviceId == afterglow::sellerDeviceId(kAccount, "macos", kSeller));
    CHECK(d.deviceId.rfind("agp1_", 0) == 0);
    CHECK(d.source == "the plugin's own machine ID");
    // Without a platform machine ID too: the seller's ID is all it needs.
    CHECK(describe(std::nullopt, false, kSeller).deviceId == d.deviceId);
    // One that breaks the rules is refused, not swapped for the platform's: a seller's bug
    // shows rather than identifying the computer another way.
    const auto bad = describe(std::string(kMachineA), false, std::string("short"));
    CHECK(bad.basis == DeviceIdentity::Basis::Seller);
    CHECK(bad.problem == DeviceIdentity::Problem::Unusable);
    CHECK(bad.deviceId.empty());
}

TEST_CASE("describeDevice: the computer's name, only when the platform has no usable ID",
          "[licensing][diagnostics]") {
    // A usable platform ID wins, name allowed or not.
    const auto platformFirst = describe(std::string(kMachineA), false, std::nullopt, "studio");
    CHECK(platformFirst.basis == DeviceIdentity::Basis::Platform);
    CHECK(platformFirst.deviceId == deviceIdFor(kMachineA));
    // None: the name, and why.
    const auto none = describe(std::nullopt, false, std::nullopt, "Studio.local");
    CHECK(none.basis == DeviceIdentity::Basis::ComputerName);
    CHECK(none.problem == DeviceIdentity::Problem::NoProblem);
    CHECK(none.platformProblem == DeviceIdentity::Problem::NoMachineId);
    CHECK(none.deviceId == afterglow::nameDeviceId(kAccount, "macos", "studio"));
    CHECK(none.source == "the computer's name");
    // A placeholder: the name, and why.
    const auto shared = describe(std::string("03000200-0400-0500-0006-000700080009"), false,
                                 std::nullopt, "studio");
    CHECK(shared.deviceId == none.deviceId);
    CHECK(shared.platformProblem == DeviceIdentity::Problem::Unusable);
    // A name that breaks the rules leaves the platform's problem.
    const auto local = describe(std::nullopt, false, std::nullopt, "localhost");
    CHECK(local.basis == DeviceIdentity::Basis::Platform);
    CHECK(local.problem == DeviceIdentity::Problem::NoMachineId);
    CHECK(local.deviceId.empty());
}

// The first identity with an ID is kept: what requests carry is what diagnostics showed, even
// if the seller's resolver later answers differently. A failure isn't kept, so a resolver
// that recovers is picked up.
TEST_CASE("describeDevice: the first ID found is the one kept", "[licensing][diagnostics]") {
    FakeClock clock{kStart};
    FakeApi api{clock};
    api.addLicense("SERIAL-1");
    MemoryStorage storage(std::make_shared<SharedFile>());
    FakeLock lock;
    FakeFingerprint fingerprint(std::string{kMachineA});
    fingerprint.seller = "short"; // refused
    CountingEntropy entropy;
    Licensing l(api.config(), LicensingPorts{api, storage, lock, clock, fingerprint, entropy});
    CHECK(l.describeDevice().deviceId.empty());

    fingerprint.seller = "studio-license-7f3a9c21"; // recovered
    const auto first = l.describeDevice();
    REQUIRE_FALSE(first.deviceId.empty());
    CHECK(first.deviceId ==
          afterglow::sellerDeviceId(kAccount, "macos", "studio-license-7f3a9c21"));

    fingerprint.seller = "another-license-0000"; // a resolver that changes its mind
    CHECK(l.describeDevice().deviceId == first.deviceId);
    l.load(0);
    REQUIRE(l.activate("SERIAL-1", 0).kind == afterglow::Outcome::Kind::Ok);
    CHECK(api.requests().back().body.find(first.deviceId) != std::string::npos);
}
