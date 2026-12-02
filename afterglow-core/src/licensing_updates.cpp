/// @file licensing_updates.cpp
/// The update check for the licence in hand.
#include "afterglow/licensing.hpp"

namespace afterglow {

UpdateCheck Licensing::checkForUpdates(std::string_view channel) {
    UpdateCheck out;
    out.kind = UpdateCheck::Kind::Refused;
    if (!ensureClient() || licenseId_.empty()) {
        out.code = "NO_LICENSE";
        return out;
    }
    if (config_.device.pluginVersion.empty()) {
        out.code = "NO_VERSION";
        return out;
    }
    return client_->checkUpdates(licenseId_, config_.device.pluginVersion,
                                 ports_.fingerprint.platformName(), channel);
}

} // namespace afterglow
