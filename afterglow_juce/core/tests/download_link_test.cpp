// The update's installer on the wire: named in the offer for this computer, and fetched
// through a link only a device holding a seat gets. Neither answer is a signed token, so both
// are read strictly: a garbled installer costs the download, never the offer.
#include "afterglow/api_client.hpp"
#include "afterglow/download.hpp"
#include "fake_api.hpp"
#include "machine.hpp"

#include <catch2/catch_test_macros.hpp>
#include <string>

using namespace afterglow;
using namespace afterglow::test;

namespace {

const std::string kLicense = "lic_01jdq8m5x3t0b6s8m4w2c9v7ra";
const std::string kArtifact = "art_01jdq8m5x3t0b6s8m4w2c9v7rb";
const std::string kCredential = "agdc_abcdefghijklmnopqrstuvwxyz234567";
const std::string kSha = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";

class Canned : public Transport {
  public:
    HttpResponse response{200, {}};
    HttpRequest last;
    int sent = 0;
    HttpResponse send(const HttpRequest& r) override {
        last = r;
        ++sent;
        return response;
    }
};

struct Client {
    Canned t;
    CountingEntropy e;
    FakeClock server{kStart};
    FakeApi api{server};
    ApiClient c{api.config(), deviceIdFor(kMachineA), t, e};
    UpdateCheck check(const std::string& installer) {
        t.response = {200, R"({"code":"UPDATE_AVAILABLE","update":{"version":"1.4.0","notes":"",)" +
                               std::string(R"("installer":)") + installer +
                               R"(},"newest":null,"download_url":"https://p.example/d"})"};
        return c.checkUpdates(kLicense, "1.3.0", "macos", "");
    }
    DownloadLink link(std::string body, int status = 200) {
        t.response = {status, std::move(body)};
        return c.downloadLink(kLicense, kCredential, kArtifact);
    }
};

std::string installerJson(const std::string& name = "Meridian 1.4.0.pkg",
                          const std::string& size = "3", const std::string& sha = kSha) {
    return R"({"id":")" + kArtifact + R"(","file_name":")" + name + R"(","size":)" + size +
           R"(,"sha256":")" + sha + R"("})";
}

std::string linkJson(const std::string& url = "https://cdn.example/i?sig=1",
                     const std::string& size = "3") {
    return R"({"url":")" + url + R"(","expires_at":"2026-12-01T13:00:00Z",)" +
           R"("file_name":"Meridian 1.4.0.pkg","size":)" + size + R"(,"sha256":")" + kSha + R"("})";
}

} // namespace

TEST_CASE("download: the offer names the installer for this computer", "[download]") {
    Client w;
    const UpdateCheck u = w.check(installerJson());
    REQUIRE(u.update);
    REQUIRE(u.update->installer);
    CHECK(u.update->installer->id == kArtifact);
    CHECK(u.update->installer->fileName == "Meridian 1.4.0.pkg");
    CHECK(u.update->installer->size == 3);
    CHECK(u.update->installer->sha256 == kSha);
    if (!buildArch().empty()) {
        // Built outside CHECK: MSVC's preprocessor misreads this raw string in a macro.
        const std::string arch = "\"arch\":\"" + std::string(buildArch()) + "\"";
        CHECK(w.t.last.body.find(arch) != std::string::npos);
    }
}

TEST_CASE("download: a garbled installer costs the download, not the offer", "[download]") {
    Client w;
    for (const std::string& bad :
         {installerJson(".."), installerJson("M.pkg", "0"), installerJson("M.pkg", "-3"),
          installerJson("M.pkg", "3.5"), installerJson("M.pkg", "99999999999999"),
          installerJson("M.pkg", "3", "nothex"), installerJson("M.pkg", "\"3\""),
          std::string(R"({"id":"art_x/../y","file_name":"M.pkg","size":3,"sha256":")") + kSha +
              "\"}",
          std::string("null"), std::string("[]")}) {
        const UpdateCheck u = w.check(bad);
        CHECK(u.kind == UpdateCheck::Kind::Available);
        REQUIRE(u.update);
        CHECK(u.update->version == "1.4.0");
        CHECK_FALSE(u.update->installer);
    }
}

TEST_CASE("download: an upgrade the licence doesn't cover is never fetched", "[download]") {
    Client w;
    w.t.response = {200,
                    R"({"code":"RELEASE_NOT_COVERED","update":null,"newest":{"version":"2.0.0",)"
                    R"("notes":"","installer":)" +
                        installerJson() + R"(},"download_url":"https://p.example/d"})"};
    const UpdateCheck u = w.c.checkUpdates(kLicense, "1.3.0", "macos", "");
    REQUIRE(u.newest);
    CHECK_FALSE(u.newest->installer);
}

TEST_CASE("download: the link is asked with the credential as a header", "[download]") {
    Client w;
    const DownloadLink l = w.link(linkJson());
    CHECK(w.t.last.path == "/v1/client/licenses/" + kLicense + "/downloads/" + kArtifact + "/link");
    CHECK(w.t.last.headers.at("Afterglow-Device-Credential") == kCredential);
    CHECK(w.t.last.body.find(kCredential) == std::string::npos);
    CHECK(w.t.last.body.find(R"("device_id":")") != std::string::npos);
    REQUIRE(l.kind == DownloadLink::Kind::Ready);
    CHECK(l.url == "https://cdn.example/i?sig=1");
    CHECK(l.installer.id == kArtifact);
    CHECK(l.installer.size == 3);
    CHECK(l.installer.sha256 == kSha);
}

TEST_CASE("download: a link that isn't one is unreachable; a 4xx is refused", "[download]") {
    Client w;
    for (const std::string& body :
         {linkJson("http://cdn.example/i"), linkJson("file:///etc/passwd"),
          linkJson("https://cdn.example/a b"), linkJson("https://"),
          linkJson("https://cdn.example/i", "0"), std::string("not json"), std::string("{}")}) {
        const DownloadLink l = w.link(body);
        CHECK(l.kind == DownloadLink::Kind::Unreachable);
        CHECK(l.url.empty());
    }
    CHECK(w.link("", 503).kind == DownloadLink::Kind::Unreachable);
    CHECK(w.link("", 0).kind == DownloadLink::Kind::Unreachable);
    CHECK(w.link(linkJson(), 302).kind == DownloadLink::Kind::Unreachable);
    const DownloadLink refused = w.link(R"({"error":{"code":"RELEASE_NOT_COVERED"}})", 403);
    CHECK(refused.kind == DownloadLink::Kind::Refused);
    CHECK(refused.errorCode == "RELEASE_NOT_COVERED");
}

TEST_CASE("download: malformed IDs are refused before sending", "[download]") {
    Client w;
    CHECK(w.c.downloadLink("lic_../x", kCredential, kArtifact).kind == DownloadLink::Kind::Refused);
    CHECK(w.c.downloadLink(kLicense, "", kArtifact).kind == DownloadLink::Kind::Refused);
    CHECK(w.c.downloadLink(kLicense, kCredential, "art_x/../y").kind ==
          DownloadLink::Kind::Refused);
    CHECK(w.c.downloadLink(kLicense, kCredential, "lic_1").kind == DownloadLink::Kind::Refused);
    CHECK(w.t.sent == 0);
}

TEST_CASE("download: Licensing asks for its own seat's link", "[download]") {
    World w;
    w.api.addLicense("SERIAL-1");
    w.api.linkBody = linkJson();
    auto& m = w.machine();
    auto f = m.format();
    (*f)->load(w.ms);
    CHECK((*f)->downloadLink(kArtifact).errorCode == "NO_LICENSE");
    REQUIRE((*f)->activate("SERIAL-1", w.ms).kind == Outcome::Kind::Ok);
    const DownloadLink l = (*f)->downloadLink(kArtifact);
    CHECK(l.kind == DownloadLink::Kind::Ready);
    const auto file = decodeLicenseCache(*m.file->blob);
    REQUIRE(file);
    CHECK(w.api.requests().back().headers.at("Afterglow-Device-Credential") == file->credential);
    // Another computer without a seat on it gets nothing.
    auto& other = w.machine(kMachineB);
    auto g = other.format();
    (*g)->load(w.ms);
    CHECK((*g)->downloadLink(kArtifact).errorCode == "NO_LICENSE");
    // The seller removes this computer's seat: the server refuses it.
    w.api.removeSeat((*f)->licenseId(), deviceIdFor(kMachineA));
    const DownloadLink gone = (*f)->downloadLink(kArtifact);
    CHECK(gone.kind == DownloadLink::Kind::Refused);
    CHECK(gone.errorCode == "NO_SEAT");
}
