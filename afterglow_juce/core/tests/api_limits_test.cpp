// What the SDK takes from the server for values it only keeps, shows or sends back: anything within
// the lengths the API's description gives (vectors/client_limits.tsv), whatever it looks like, so
// that a server can change its IDs and secrets under plugins already installed.
#include "api_wire.hpp"
#include "fake_api.hpp"
#include "machine.hpp"
#include "vectors.hpp"

#include <catch2/catch_test_macros.hpp>
#include <map>
#include <string>

using afterglow::Answer;
using afterglow::ApiClient;
using afterglow::HttpResponse;
using afterglow::UpdateCheck;
using namespace afterglow::test;

namespace {

constexpr std::int64_t kNow = 1'795'780'800;
const std::string kSha(64, 'a');

struct Canned : afterglow::Transport {
    HttpResponse response{200, {}};
    HttpResponse send(const afterglow::HttpRequest&) override { return response; }
};

struct Client {
    Canned t;
    CountingEntropy e;
    FakeClock server{kNow};
    FakeApi api{server};
    ApiClient c{api.config(), deviceIdFor(kMachineA), t, e};
};

/// start, filled up with visible characters to size bytes.
std::string filled(std::string start, std::size_t size, char with) {
    REQUIRE(start.size() < size);
    start.resize(size, with);
    return start;
}

std::string text(const std::string& key, const std::string& value) {
    return '"' + key + "\":\"" + value + '"';
}

/// The grant a server answers, with its fields replaced from with.
std::string grant(const std::map<std::string, std::string>& with) {
    std::map<std::string, std::string> f{
        {"device_code", "agdg_abc"},
        {"user_code", "KQ7-4MX"},
        {"verification_uri", "https://portal.example/activate"},
        {"verification_uri_complete", "https://portal.example/activate?code=KQ7-4MX"}};
    for (const auto& [k, v] : with) {
        f[k] = v;
    }
    std::string body = "{\"expires_in\":900,\"interval\":5";
    for (const auto& [k, v] : f) {
        body += "," + text(k, v);
    }
    return body + "}";
}

bool grantTaken(const std::map<std::string, std::string>& with) {
    Client w;
    w.t.response = {200, grant(with)};
    return w.c.startDeviceGrant().kind == Answer::Kind::Done;
}

bool linkTaken(const std::string& url) {
    Client w;
    w.t.response = {200, "{" + text("url", url) + "," + text("file_name", "A.pkg") + "," +
                             text("sha256", kSha) + ",\"size\":10}"};
    return w.c.downloadLink("lic_1", "agdc_x", "art_1").kind ==
           afterglow::DownloadLink::Kind::Ready;
}

/// Whether an update check's answer reads, and with its installer.
bool offerTaken(const std::string& key, const std::string& version, const std::string& artifact,
                const std::string& page) {
    Client w;
    const std::string code = key == "update" ? "UPDATE_AVAILABLE" : "RELEASE_NOT_COVERED";
    w.t.response = {200, "{" + text("code", code) + "," + text("download_url", page) + ",\"" + key +
                             "\":{" + text("version", version) + "," + text("notes", "Faster.") +
                             ",\"installer\":{" + text("id", artifact) + "," +
                             text("file_name", "A.pkg") + "," + text("sha256", kSha) +
                             ",\"size\":10}}}"};
    const UpdateCheck u = w.c.checkUpdates("lic_1", "1.0.0", "macos", "");
    return key == "update" ? u.update && u.update->installer : u.newest.has_value();
}

/// Whether an activation brings the credential, over the wire and through the token.
bool credentialTaken(const std::string& credential) {
    FakeClock server{kNow};
    FakeApi api{server};
    CountingEntropy entropy;
    ApiClient client{api.config(), deviceIdFor(kMachineA), api, entropy};
    api.addLicense("S");
    api.tamper = [&](std::string& body) {
        const std::string key = "\"device_credential\":\"";
        if (const auto at = body.find(key); at != std::string::npos) {
            const auto from = at + key.size();
            body.replace(from, body.find('"', from) - from, credential);
        }
    };
    const Answer a = client.activate("S", kNow);
    return a.kind == Answer::Kind::Token && a.credential == credential;
}

const std::string kPage = "https://portal.example/downloads";

/// Whether the SDK takes a value of size bytes in the field.
bool taken(const std::string& field, std::size_t size) {
    if (field == "device_credential") {
        return credentialTaken(filled("agdc2.", size, '~'));
    }
    if (field == "device_code" || field == "user_code") {
        return grantTaken({{field, filled("K:", size, 'q')}});
    }
    if (field == "verification_uri" || field == "verification_uri_complete") {
        return grantTaken({{field, filled("https://p.example/", size, 'q')}});
    }
    if (field == "license_id") {
        return afterglow::wire::licenseIdShaped(filled("lic_", size, 'Z'));
    }
    if (field == "url") {
        return linkTaken(filled("https://cdn.example/", size, 'q'));
    }
    if (field == "download_url") {
        return offerTaken("update", "1.4.0", "art_1", filled("https://p.example/", size, 'q'));
    }
    if (field == "update.version" || field == "newest.version") {
        return offerTaken(field.substr(0, 6), filled("1.4.0-", size, 'b'), "art_1", kPage);
    }
    if (field == "update.installer.id") {
        return offerTaken("update", "1.4.0", filled("art_", size, 'Z'), kPage);
    }
    if (field == "token") {
        return size <= afterglow::kMaxTokenBytes;
    }
    FAIL("a field with a limit this test doesn't try: " << field);
    return false;
}

} // namespace

TEST_CASE("limits: every length the API may use is taken, and no more", "[client][limits]") {
    int checked = 0;
    for (const auto& row : vectors::rows("client_limits.tsv", 2)) {
        const std::size_t most = std::stoul(row[1]);
        INFO(row[0] << " " << most);
        if (row[0] == "newest.installer.id") {
            continue; // an upgrade's installer is never read: the licence doesn't cover it
        }
        CHECK(taken(row[0], most));
        CHECK_FALSE(taken(row[0], most + 1));
        ++checked;
    }
    CHECK(checked >= 12);
}

TEST_CASE("limits: what could leave its place is refused, whatever its length",
          "[client][limits]") {
    for (const char* secret :
         {"", "two words", "line\\nfeed", "tab\\tin", "agdc_\\u00e9", "\\u007f"}) {
        INFO(secret);
        CHECK_FALSE(credentialTaken(secret));
        CHECK_FALSE(grantTaken({{"device_code", secret}}));
        CHECK_FALSE(grantTaken({{"user_code", secret}}));
    }
    for (const char* page : {"", "file:///etc/passwd", "javascript:alert(1)", "https://a b"}) {
        INFO(page);
        CHECK_FALSE(grantTaken({{"verification_uri", page}}));
        CHECK_FALSE(grantTaken({{"verification_uri_complete", page}}));
    }
    // The page to open need not start with the one to type: a short link and a long one.
    CHECK(grantTaken({{"verification_uri", "https://ag.example/go"}}));
}

TEST_CASE("limits: a grant's times are brought into range, not refused", "[client][limits]") {
    struct Case {
        const char* times;
        std::int64_t expires;
        std::int64_t interval;
    };
    for (const Case& c : {Case{R"("expires_in":900,"interval":5)", 900, 5},
                          Case{R"("expires_in":86400,"interval":1000)", 3600, 300},
                          Case{R"("expires_in":99999999999999999999,"interval":0)", 3600, 1},
                          Case{R"("expires_in":60)", 60, 5}}) {
        INFO(c.times);
        Client w;
        std::string body = grant({});
        const std::string was = R"("expires_in":900,"interval":5)";
        body.replace(body.find(was), was.size(), c.times);
        w.t.response = {200, body};
        const auto a = w.c.startDeviceGrant();
        REQUIRE(a.kind == Answer::Kind::Done);
        CHECK(a.grant.expiresIn == c.expires);
        CHECK(a.grant.interval == c.interval);
    }
    Client w;
    w.t.response = {200, R"({"device_code":"agdg_abc"})"}; // the API's, and not one to go by
    CHECK(w.c.startDeviceGrant().errorCode == afterglow::outcome::kNotTrusted);
    w.t.response = {200, "<html>Sign in to the Wi-Fi</html>"};
    CHECK(w.c.startDeviceGrant().errorCode.empty());
}

// A server that has something to say where it says nothing today must not leave the plugin
// thinking its seat is still taken, or freed when it isn't.
TEST_CASE("done: a release answers with no body, or with the API's own", "[client]") {
    Client w;
    for (const HttpResponse& yes : {HttpResponse{204, {}}, HttpResponse{200, "{}"},
                                    HttpResponse{202, R"({"seat_frees_at":"2030-01-01"})"}}) {
        INFO(yes.status << " " << yes.body);
        w.t.response = yes;
        CHECK(w.c.release("lic_1", "agdc_x").kind == Answer::Kind::Done);
        CHECK(w.c.deactivate("lic_1", "agdc_x").kind == Answer::Kind::Done);
    }
    for (const HttpResponse& no :
         {HttpResponse{200, {}}, HttpResponse{200, "<html>Sign in to the Wi-Fi</html>"},
          HttpResponse{200, "[]"}, HttpResponse{302, "{}"}}) {
        INFO(no.status << " " << no.body);
        w.t.response = no;
        CHECK(w.c.release("lic_1", "agdc_x").kind == Answer::Kind::Unreachable);
        CHECK(w.c.deactivate("lic_1", "agdc_x").kind == Answer::Kind::Unreachable);
    }
}

TEST_CASE("client: Retry-After is read as whole seconds, a day at most", "[client]") {
    Client w;
    const auto wait = [&](const char* header) {
        w.t.response = {503, {}, header};
        return w.c.validate("lic_1", "", kNow).retryAfterSeconds;
    };
    CHECK(wait("") == 0);
    CHECK(wait("120") == 120);
    CHECK(wait("999999999999999999999999999") == 86400);
    for (const char* other : {"-5", "1.5", "soon", "Wed, 21 Oct 2026 07:28:00 GMT"}) {
        INFO(other);
        CHECK(wait(other) == 0);
    }
}
