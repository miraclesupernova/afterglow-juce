/// @file api_updates.cpp
/// The update check's call. Its answer is not a signed token: nothing here is a
/// decision about the licence, only an offer, so it is read strictly and never trusted for
/// more than words to show and an http(s) page to open.
#include "afterglow/api_client.hpp"
#include "afterglow/download.hpp"
#include "api_wire.hpp"
#include "json.hpp"

#include <algorithm>
#include <string>

namespace afterglow {
namespace {

using wire::kMaxAnswerBytes;
using wire::member;
using wire::pageShaped;
using wire::transient;

/// A version as the server writes one: SemVer characters, at most 64.
bool versionShaped(std::string_view v) {
    return !v.empty() && v.size() <= 64 && std::all_of(v.begin(), v.end(), [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
               c == '.' || c == '-';
    });
}

} // namespace

namespace wire {

/// A size as the server writes one: 1 to 12 digits (kMaxInstallerBytes has 10).
static std::optional<std::uint64_t> sizeMember(const detail::JsonValue& doc, std::string_view key) {
    const auto* v = doc.member(key);
    if (v == nullptr || v->type != detail::JsonValue::Type::Number || v->text.empty() ||
        v->text.size() > 12 ||
        !std::all_of(v->text.begin(), v->text.end(), [](char c) { return c >= '0' && c <= '9'; })) {
        return std::nullopt;
    }
    return std::stoull(v->text);
}

std::optional<Installer> readInstaller(const detail::JsonValue& o, std::string_view id) {
    Installer i;
    i.id = id.empty() ? o.stringMember("id").value_or("") : std::string(id);
    i.fileName = o.stringMember("file_name").value_or("");
    i.sha256 = o.stringMember("sha256").value_or("");
    i.size = sizeMember(o, "size").value_or(0);
    return installerShaped(i) ? std::optional<Installer>(std::move(i)) : std::nullopt;
}

} // namespace wire

namespace {

/// The offer at key, or nothing when there is none or it is not one.
std::optional<UpdateOffer> readOffer(const detail::JsonValue& doc, std::string_view key) {
    const auto* o = doc.member(key);
    if (o == nullptr || o->type != detail::JsonValue::Type::Object) {
        return std::nullopt;
    }
    UpdateOffer offer;
    offer.version = o->stringMember("version").value_or("");
    offer.notes = o->stringMember("notes").value_or("");
    if (!versionShaped(offer.version) || offer.notes.size() > 80000) {
        return std::nullopt;
    }
    // A garbled installer costs the download, not the offer: the portal still works.
    if (const auto* i = o->member("installer");
        i != nullptr && i->type == detail::JsonValue::Type::Object) {
        offer.installer = wire::readInstaller(*i);
    }
    return offer;
}

/// A result code as the API writes them: capitals and underscores.
bool codeShaped(std::string_view c) {
    return !c.empty() && c.size() <= 64 && std::all_of(c.begin(), c.end(), [](char ch) {
        return (ch >= 'A' && ch <= 'Z') || ch == '_';
    });
}

UpdateCheck::Kind kindOf(std::string_view code) {
    if (code == "UPDATE_AVAILABLE") {
        return UpdateCheck::Kind::Available;
    }
    if (code == "RELEASE_NOT_COVERED") {
        return UpdateCheck::Kind::NotCovered;
    }
    if (code == "UP_TO_DATE") {
        return UpdateCheck::Kind::UpToDate;
    }
    return UpdateCheck::Kind::Refused;
}

} // namespace

UpdateCheck ApiClient::checkUpdates(std::string_view licenseId, std::string_view version,
                                    std::string_view platform, std::string_view channel) {
    UpdateCheck out;
    if (!wire::licenseIdShaped(licenseId) || !versionShaped(version)) {
        out.kind = UpdateCheck::Kind::Refused;
        out.code = "INVALID_UPDATE_QUERY";
        return out;
    }
    std::string members = member("version", version) + "," + member("platform", platform);
    if (!channel.empty()) {
        members += "," + member("channel", channel);
    }
    if (!buildArch().empty()) {
        members += "," + member("arch", buildArch());
    }
    const HttpResponse response =
        post("/v1/client/licenses/" + std::string(licenseId) + "/updates", members);
    if (transient(response.status) || response.status >= 300 ||
        response.body.size() > kMaxAnswerBytes) {
        if (response.status >= 400 && !transient(response.status)) {
            out.kind = UpdateCheck::Kind::Refused;
            out.code = wire::refused(response).errorCode;
        }
        return out;
    }
    const auto doc = detail::parseJson(response.body);
    if (!doc) {
        return out;
    }
    const std::string code = doc->stringMember("code").value_or("");
    if (!codeShaped(code)) {
        return out;
    }
    out.code = code;
    out.kind = kindOf(code);
    out.update = readOffer(*doc, "update");
    out.newest = readOffer(*doc, "newest");
    out.downloadUrl = doc->stringMember("download_url").value_or("");
    const bool offers =
        out.kind == UpdateCheck::Kind::Available || out.kind == UpdateCheck::Kind::NotCovered;
    // An offer needs its release and a page to open; anything else is not an answer.
    if ((out.kind == UpdateCheck::Kind::Available && !out.update) ||
        (out.kind == UpdateCheck::Kind::NotCovered && !out.newest) ||
        (offers && !pageShaped(out.downloadUrl))) {
        return UpdateCheck{};
    }
    if (out.kind != UpdateCheck::Kind::Available && out.newest) {
        out.newest->installer.reset(); // an upgrade the licence doesn't cover isn't fetched
    }
    if (!offers) {
        out.update.reset();
        out.newest.reset();
        out.downloadUrl.clear();
    }
    return out;
}

} // namespace afterglow
