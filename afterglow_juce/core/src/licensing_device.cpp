/// @file licensing_device.cpp
/// How this computer is identified to the server, and the API client made for it.
#include "afterglow/fingerprint.hpp"
#include "afterglow/licensing.hpp"

#include <utility>

namespace afterglow {

bool Licensing::ensureClient() {
    if (client_) {
        return true;
    }
    if (!validConfig(config_)) {
        return false;
    }
    const DeviceIdentity device = describeDevice();
    if (device.deviceId.empty()) {
        return false;
    }
    client_.emplace(config_, device.deviceId, ports_.transport, ports_.entropy);
    return true;
}

DeviceIdentity Licensing::describeDevice() const {
    if (identity_) {
        return *identity_;
    }
    DeviceIdentity d = identify();
    if (!d.deviceId.empty()) {
        identity_ = d;
    }
    return d;
}

DeviceIdentity Licensing::identify() const {
    DeviceIdentity d;
    d.platform = std::string(ports_.fingerprint.platformName());
    d.source = machineIdSource(d.platform);
    d.spec = kFingerprintSpec;
    // The ID is derived from the account: a build without a valid one has none, whatever the
    // machine, and support must look at the build, not the computer.
    if (!validConfig(config_)) {
        d.problem = DeviceIdentity::Problem::BadConfig;
        return d;
    }
    // The seller's own ID replaces the platform's; one that breaks the rules is the seller's
    // bug to see, not a reason to quietly identify the computer another way.
    if (const auto seller = ports_.fingerprint.sellerId()) {
        d.basis = DeviceIdentity::Basis::Seller;
        d.source = "the plugin's own machine ID";
        auto id = sellerDeviceId(config_.accountId, d.platform, *seller);
        d.problem = id ? DeviceIdentity::Problem::NoProblem : DeviceIdentity::Problem::Unusable;
        d.deviceId = std::move(id).value_or(std::string());
        return d;
    }
    const auto machine = ports_.fingerprint.machineId();
    auto id = machine ? deviceId(config_.accountId, d.platform, *machine) : std::nullopt;
    if (id) {
        d.deviceId = std::move(*id);
        return d;
    }
    d.problem = machine ? DeviceIdentity::Problem::Unusable : DeviceIdentity::Problem::NoMachineId;
    // Only then, and only if the seller allows it: the computer's name.
    if (const auto name = ports_.fingerprint.computerName()) {
        if (auto byName = nameDeviceId(config_.accountId, d.platform, *name)) {
            d.basis = DeviceIdentity::Basis::ComputerName;
            d.source = "the computer's name";
            d.platformProblem = d.problem;
            d.problem = DeviceIdentity::Problem::NoProblem;
            d.deviceId = std::move(*byName);
        }
    }
    return d;
}

} // namespace afterglow
