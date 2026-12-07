/// @file api_download.cpp
/// The link to an update's installer. Like the update check's, its answer is not a signed
/// token: it is trusted for a URL to fetch with no credentials, and for the size and hash the
/// bytes must match before the plugin keeps them.
#include "afterglow/api_client.hpp"
#include "api_wire.hpp"
#include "json.hpp"

namespace afterglow {

namespace {

/// An https URL of printable ASCII: a download never goes over plain http, nor to a scheme
/// the system would hand to some other program.
bool fetchShaped(std::string_view u) {
    return u.size() > 8 && u.size() <= 4096 && (u.substr(0, 8) == "https://") &&
           std::all_of(u.begin(), u.end(), [](char c) { return c > 0x20 && c < 0x7F; });
}

} // namespace

DownloadLink ApiClient::downloadLink(std::string_view licenseId, std::string_view credential,
                                     std::string_view artifactId) {
    DownloadLink out;
    if (!wire::licenseIdShaped(licenseId) || !wire::credentialShaped(credential) ||
        !wire::idShaped(artifactId, "art_")) {
        out.kind = DownloadLink::Kind::Refused;
        out.errorCode = "INVALID_DOWNLOAD";
        return out;
    }
    const HttpResponse response =
        post("/v1/client/licenses/" + std::string(licenseId) + "/downloads/" +
                 std::string(artifactId) + "/link",
             {}, {{"Afterglow-Device-Credential", std::string(credential)}});
    out.status = response.status;
    if (wire::transient(response.status)) {
        return out;
    }
    if (response.status >= 400) {
        out.kind = DownloadLink::Kind::Refused;
        out.errorCode = wire::refused(response).errorCode;
        return out;
    }
    if (response.status >= 300 || response.body.size() > wire::kMaxAnswerBytes) {
        return out;
    }
    const auto doc = detail::parseJson(response.body);
    if (!doc) {
        return out;
    }
    auto installer = wire::readInstaller(*doc, artifactId);
    std::string url = doc->stringMember("url").value_or("");
    if (!installer || !fetchShaped(url)) {
        return out;
    }
    out.kind = DownloadLink::Kind::Ready;
    out.url = std::move(url);
    out.installer = std::move(*installer);
    return out;
}

} // namespace afterglow
