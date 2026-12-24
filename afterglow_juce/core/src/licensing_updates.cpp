/// @file licensing_updates.cpp
/// The update check for the licence in hand.
#include "afterglow/coverage.hpp"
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
    // A build may call itself "1.2"; the server's versions have three numbers.
    return client_->checkUpdates(licenseId_, wholeVersion(config_.device.pluginVersion),
                                 ports_.fingerprint.platformName(), channel);
}

DownloadLink Licensing::downloadLink(std::string_view artifactId) {
    if (!ensureClient() || licenseId_.empty() || credential_.empty()) {
        DownloadLink out;
        out.kind = DownloadLink::Kind::Refused;
        out.errorCode = "NO_LICENSE";
        return out;
    }
    return client_->downloadLink(licenseId_, credential_, artifactId);
}

} // namespace afterglow
