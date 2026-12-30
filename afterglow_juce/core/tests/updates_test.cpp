// The update check: the server's answer read strictly, since it is not a signed
// token; only words to show and an http(s) page to open ever come out of it.
#include "afterglow/api_client.hpp"
#include "fake_api.hpp"
#include "machine.hpp"

#include <catch2/catch_test_macros.hpp>
#include <string>

using afterglow::ApiClient;
using afterglow::HttpRequest;
using afterglow::HttpResponse;
using afterglow::UpdateCheck;
using namespace afterglow::test;

namespace {

constexpr std::int64_t kNow = 1'795'780'800;
const std::string kLicense = "lic_01jdq8m5x3t0b6s8m4w2c9v7ra";

class Canned : public afterglow::Transport {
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
    FakeClock server{kNow};
    FakeApi api{server};
    ApiClient c{api.config(), deviceIdFor(kMachineA), t, e};
    UpdateCheck check(std::string body, int status = 200) {
        t.response = {status, std::move(body)};
        return c.checkUpdates(kLicense, "1.3.0", "macos", "");
    }
};

const char* kOffer = R"({"code":"UPDATE_AVAILABLE","update":{"version":"1.4.0","channel":"stable",)"
                     R"("release_date":"2026-11-20T00:00:00Z","notes":"Faster."},"newest":null,)"
                     R"("download_url":"https://portal.example.com/downloads?license=lic_1"})";

} // namespace

TEST_CASE("updates: the request names the licence, the plugin's version and platform",
          "[updates]") {
    Client w;
    const UpdateCheck u = w.check(kOffer);
    CHECK(w.t.last.path == "/v1/client/licenses/" + kLicense + "/updates");
    CHECK(w.t.last.body.find(R"("version":"1.3.0")") != std::string::npos);
    CHECK(w.t.last.body.find(R"("platform":"macos")") != std::string::npos);
    CHECK(w.t.last.body.find(R"("device_id":")") != std::string::npos);
    CHECK(u.kind == UpdateCheck::Kind::Available);
    REQUIRE(u.update);
    CHECK(u.update->version == "1.4.0");
    CHECK(u.update->notes == "Faster.");
    CHECK_FALSE(u.newest);
    CHECK(u.downloadUrl == "https://portal.example.com/downloads?license=lic_1");
}

TEST_CASE("updates: not covered names the newest; up to date and refusals offer nothing",
          "[updates]") {
    Client w;
    UpdateCheck u = w.check(
        R"({"code":"RELEASE_NOT_COVERED","update":null,"newest":{"version":"2.0.0","notes":""},)"
        R"("download_url":"https://p.example/downloads"})");
    CHECK(u.kind == UpdateCheck::Kind::NotCovered);
    REQUIRE(u.newest);
    CHECK(u.newest->version == "2.0.0");
    u = w.check(R"({"code":"UP_TO_DATE","update":null,"newest":null})");
    CHECK(u.kind == UpdateCheck::Kind::UpToDate);
    u = w.check(
        R"({"code":"NOT_ACTIVATED","update":null,"newest":null,"download_url":"https://p.example/x"})");
    CHECK(u.kind == UpdateCheck::Kind::Refused);
    CHECK(u.code == "NOT_ACTIVATED");
    CHECK(u.downloadUrl.empty()); // nothing to open when nothing is offered
}

TEST_CASE("updates: every address the API's pages have is taken", "[updates]") {
    Client w;
    for (const std::string url :
         {"https://northfold.portal.afterglow.audio/downloads?license=lic_01HZX3",
          "https://northfold.test.portal.example.com/downloads?license=lic_01HZX3",
          "http://northfold.portal.localhost:8080/downloads?license=lic_01HZX3",
          "https://shop.example/a%20b/~me/?q=x+y&u=a@b.c&t=(1),*!'[2];z:3#end"}) {
        INFO(url);
        const UpdateCheck u =
            w.check(R"({"code":"UPDATE_AVAILABLE","update":{"version":"1.4.0"},"download_url":")" +
                    url + R"("})");
        CHECK(u.downloadUrl == url);
    }
}

TEST_CASE("updates: an answer that is not one offers nothing", "[updates]") {
    Client w;
    const char* const bodies[] = {
        R"j({"code":"UPDATE_AVAILABLE","update":null,"download_url":"https://p.example/d"})j",
        R"j({"code":"UPDATE_AVAILABLE","update":{"version":"1.4.0"},"download_url":"javascript:alert(1)"})j",
        R"j({"code":"UPDATE_AVAILABLE","update":{"version":"1.4.0"},"download_url":"file:///etc/passwd"})j",
        R"j({"code":"UPDATE_AVAILABLE","update":{"version":"1.4.0"},"download_url":"https://p.example/$(touch${IFS}x)"})j",
        R"j({"code":"UPDATE_AVAILABLE","update":{"version":"1.4.0"},"download_url":"https://p.example/`id`"})j",
        R"j({"code":"UPDATE_AVAILABLE","update":{"version":"1.4.0"},"download_url":"https://p.example/\";id;\""})j",
        R"j({"code":"UPDATE_AVAILABLE","update":{"version":"1.4.0"},"download_url":"https://p.example/a\\b"})j",
        R"j({"code":"UPDATE_AVAILABLE","update":{"version":"1.4.0"},"download_url":"https://p.example/50%"})j",
        R"j({"code":"UPDATE_AVAILABLE","update":{"version":"1.4.0"},"download_url":"https:///d"})j",
        R"j({"code":"UPDATE_AVAILABLE","update":{"version":"1.4.0 <x>"},"download_url":"https://p.example/d"})j",
        R"j({"code":"update available"})j",
        "not json",
    };
    for (const char* body : bodies) {
        const UpdateCheck u = w.check(body);
        CHECK(u.kind == UpdateCheck::Kind::Unreachable);
        CHECK_FALSE(u.update);
        CHECK(u.downloadUrl.empty());
    }
    CHECK(w.check("", 503).kind == UpdateCheck::Kind::Unreachable);
    const UpdateCheck refused =
        w.check(R"j({"error":{"code":"INVALID_UPDATE_QUERY","message":"x"}})j", 422);
    CHECK(refused.kind == UpdateCheck::Kind::Refused);
    CHECK(refused.code == "INVALID_UPDATE_QUERY");
}

TEST_CASE("updates: a bad licence ID or version is refused before sending", "[updates]") {
    Client w;
    CHECK(w.c.checkUpdates("lic_../validate", "1.3.0", "macos", "").code == "INVALID_UPDATE_QUERY");
    CHECK(w.c.checkUpdates(kLicense, "", "macos", "").code == "INVALID_UPDATE_QUERY");
    CHECK(w.c.checkUpdates(kLicense, "1.3.0\",\"x\":\"", "macos", "").code ==
          "INVALID_UPDATE_QUERY");
    CHECK(w.t.sent == 0);
}

TEST_CASE("updates: no licence or no version asks nothing", "[updates]") {
    World w;
    auto f = w.machine().format();
    (*f)->load(w.ms);
    const afterglow::UpdateCheck u = (*f)->checkForUpdates();
    CHECK(u.kind == UpdateCheck::Kind::Refused);
    CHECK(u.code == "NO_LICENSE");
    CHECK(w.api.calls("/updates") == 0);
}

TEST_CASE("updates: a build that did not say its version is not asked about", "[updates]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto f = w.machine().format();
    (*f)->load(w.ms);
    REQUIRE((*f)->activate("SERIAL-1", w.ms).kind == afterglow::Outcome::Kind::Ok);
    const afterglow::UpdateCheck u = (*f)->checkForUpdates();
    CHECK(u.code == "NO_VERSION");
    CHECK(w.api.calls("/updates") == 0);
}

// JUCE projects often carry a two-number version. The server reads three, and refuses
// anything else: the build's version is completed before it asks.
TEST_CASE("updates: a build with a short version is still offered its update", "[updates]") {
    for (const char* version : {"1.2", "1", "1.2.0"}) {
        INFO(version);
        World w;
        w.api.addLicense("SERIAL-1");
        auto& m = w.machine();
        m.pluginVersion = version;
        auto f = m.format();
        (*f)->load(w.ms);
        REQUIRE((*f)->activate("SERIAL-1", w.ms).kind == afterglow::Outcome::Kind::Ok);
        const afterglow::UpdateCheck u = (*f)->checkForUpdates();
        CHECK(u.code == "UP_TO_DATE");
        CHECK(u.kind != UpdateCheck::Kind::Refused);
        CHECK(w.api.calls("/updates") == 1);
    }
}
