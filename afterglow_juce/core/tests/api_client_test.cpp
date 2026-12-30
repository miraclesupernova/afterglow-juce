// The client API calls: the requests on the wire, and which answers are trusted.
#include "afterglow/api_client.hpp"
#include "api_wire.hpp"
#include "fake_api.hpp"
#include "json.hpp"

#include <catch2/catch_test_macros.hpp>
#include <functional>
#include <string>
#include <utility>
#include <vector>

using afterglow::Answer;
using afterglow::ApiClient;
using afterglow::ApiConfig;
using afterglow::DeviceDetails;
using afterglow::HttpRequest;
using afterglow::HttpResponse;
using afterglow::detail::parseJson;
using namespace afterglow::test;

namespace {

constexpr std::int64_t kNow = 1'795'780'800;

/// Answers every request with one canned response, and keeps the last request.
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

struct World {
    FakeClock server{kNow};
    FakeApi api{server};
    CountingEntropy entropy;
    ApiClient client{api.config(), deviceIdFor(kMachineA), api, entropy};
};

std::string field(const HttpRequest& r, const char* key) {
    const auto doc = parseJson(r.body);
    REQUIRE(doc);
    return doc->stringMember(key).value_or("<absent>");
}

} // namespace

TEST_CASE("client: an activation's request and its trusted answer", "[client]") {
    World w;
    w.api.addLicense("SERIAL-1");
    const Answer a = w.client.activate("SERIAL-1", kNow);
    REQUIRE(a.kind == Answer::Kind::Token);
    CHECK(a.claims.valid);
    CHECK(a.claims.sub == w.api.license(a.claims.sub).id);
    CHECK(a.credential.rfind("agdc_", 0) == 0);
    const HttpRequest& r = w.api.requests().back();
    CHECK(r.method == "POST");
    CHECK(r.path == "/v1/client/activations");
    CHECK(r.headers.at("Authorization") == "Bearer agpk_test_fake");
    CHECK(r.headers.at("Content-Type") == "application/json");
    CHECK(field(r, "product_id") == w.api.config().productId);
    CHECK(field(r, "device_id") == deviceIdFor(kMachineA));
    CHECK(field(r, "serial") == "SERIAL-1");
    const std::string nonce = field(r, "nonce");
    CHECK(nonce.size() == 43);
    w.client.activate("SERIAL-1", kNow);
    CHECK(field(w.api.requests().back(), "nonce") != nonce); // fresh per request
}

TEST_CASE("client: a migration sends the file byte for byte, and reads as an activation",
          "[client]") {
    World w;
    w.api.addLicense("OLD-0001");
    const std::string file("\xef\xbb\xbfOLD LICENCE\r\n\0\xff", 17); // a BOM, CRLF, NUL, 0xFF
    w.api.legacyFiles[file] = "OLD-0001";
    const Answer a = w.client.migrate(file, kNow);
    REQUIRE(a.kind == Answer::Kind::Token);
    CHECK(a.claims.valid);
    CHECK(a.credential.rfind("agdc_", 0) == 0);
    CHECK(w.api.lastLegacyFile == file);
    const HttpRequest& r = w.api.requests().back();
    CHECK(r.path == "/v1/client/migrations");
    CHECK(field(r, "device_id") == deviceIdFor(kMachineA));
    CHECK(field(r, "serial") == "<absent>");
    CHECK(field(r, "nonce").size() == 43);

    const Answer no = w.client.migrate("someone else's file", kNow);
    REQUIRE(no.kind == Answer::Kind::Token);
    CHECK_FALSE(no.claims.valid);
    CHECK(no.claims.code == "NOT_FOUND");
}

TEST_CASE("client: a wrong serial is a signed denial with no licence", "[client]") {
    World w;
    const Answer a = w.client.activate("NOPE", kNow);
    REQUIRE(a.kind == Answer::Kind::Token);
    CHECK_FALSE(a.claims.valid);
    CHECK(a.claims.code == "NOT_FOUND");
    CHECK(a.credential.empty());
}

TEST_CASE("client: a serial with quotes and backslashes stays one JSON string", "[client]") {
    World w;
    w.client.activate("a\",\"serial\":\"b\\", kNow);
    CHECK(field(w.api.requests().back(), "serial") == "a\",\"serial\":\"b\\");
}

TEST_CASE("client: answers that are not this request's own are Unreachable", "[client]") {
    World w;
    const auto& l = w.api.addLicense("S");
    const Answer good = w.client.activate("S", kNow);
    REQUIRE(good.kind == Answer::Kind::Token);
    const std::string replayed = good.token; // a captured answer to an earlier request
    const std::string forged = w.api.sign(R"({"iss":"afterglow"})");
    for (const auto& swap : {std::pair<std::string, std::string>{"\"token\":\"", replayed + "\""},
                             {"\"token\":\"", forged + "\""}}) {
        w.api.tamper = [&](std::string& body) {
            const auto at = body.find(swap.first) + swap.first.size();
            body.replace(at, body.find('"', at) - at + 1, swap.second);
        };
        CHECK(w.client.validate(l.id, "", kNow).kind == Answer::Kind::Unreachable);
    }
    for (const char* garbage : {"", "not json", "{}", "{\"token\":1}", "[]"}) {
        w.api.tamper = [&](std::string& body) { body = garbage; };
        INFO(garbage);
        CHECK(w.client.validate(l.id, "", kNow).kind == Answer::Kind::Unreachable);
    }
    // A valid activation must bring a credential the plugin can keep and send back.
    for (const std::string& cred : {std::string(), std::string("agdc_two words"),
                                    std::string("agdc_\\n"), std::string(257, 'a')}) {
        w.api.tamper = [&](std::string& body) {
            const std::string key = "\"device_credential\":\"";
            const auto at = body.find(key) + key.size();
            body.replace(at, body.find('"', at) - at, cred);
        };
        INFO(cred);
        CHECK(w.client.activate("S", kNow).kind == Answer::Kind::Unreachable);
    }
}

TEST_CASE("client: a signed token about anything else is not trusted", "[client]") {
    World w;
    const auto& l = w.api.addLicense("S");
    REQUIRE(w.client.activate("S", kNow).kind == Answer::Kind::Token);
    const auto config = w.api.config();
    // Each binding alone: the server's own answer, re-signed with one claim changed.
    const std::pair<std::string, std::string> swaps[] = {
        {deviceIdFor(kMachineA), deviceIdFor(kMachineB)},
        {config.accountId, "acc_01jdq8m5x3t0b6s8m4w2c9v7rb"},
        {config.productId, "prd_01jdq8m5x3t0b6s8m4w2c9v7rb"},
        {"\"mode\":\"test\"", "\"mode\":\"live\""},
        {"\"sub\":\"" + l.id, "\"sub\":\"lic_01jdq8m5x3t0b6s8m4w2c9v7zz"},
        {"\"nonce\":\"", "\"nonce\":\"x"},
    };
    for (const auto& swap : swaps) {
        INFO(swap.first << " -> " << swap.second);
        w.api.tamper = [&](std::string& body) { w.api.resign(body, swap.first, swap.second); };
        CHECK(w.client.validate(l.id, "", kNow).kind == Answer::Kind::Unreachable);
    }
    // An offline file's token is never a live answer: its times are judged on this machine's
    // clock, and the skew a live answer measures would let it run on the server's.
    w.api.tamper = [&](std::string& body) {
        w.api.resign(body, "\"valid\":true", "\"offline\":true,\"valid\":true");
    };
    CHECK(w.client.validate(l.id, "", kNow).kind == Answer::Kind::Unreachable);
    w.api.tamper = [&](std::string& body) { w.api.resign(body, "", ""); };
    CHECK(w.client.validate(l.id, "", kNow).kind == Answer::Kind::Token); // the harness is sound
}

TEST_CASE("client: an answer larger than any the API sends is not read", "[client]") {
    World w;
    const auto& l = w.api.addLicense("S");
    REQUIRE(w.client.activate("S", kNow).kind == Answer::Kind::Token);
    std::size_t pad = 1000;
    w.api.tamper = [&](std::string& body) {
        body.insert(1, "\"pad\":\"" + std::string(pad, 'x') + "\",");
    };
    CHECK(w.client.validate(l.id, "", kNow).kind == Answer::Kind::Token);
    pad = 64 * 1024;
    CHECK(w.client.validate(l.id, "", kNow).kind == Answer::Kind::Unreachable);
}

TEST_CASE("client: the mode is the publishable key's", "[client]") {
    using afterglow::keyMode;
    CHECK(keyMode("agpk_live_abc") == "live");
    CHECK(keyMode("agpk_test_abc") == "test");
    for (const char* bad : {"", "agpk_live_", "agpk_prod_abc", "agsk_live_abc", "pk_live_abc",
                            "agpk_test_a b", "AGPK_LIVE_ABC"}) {
        INFO(bad);
        CHECK(keyMode(bad).empty());
    }
    World w;
    auto config = w.api.config();
    CHECK(afterglow::validConfig(config));
    const std::function<void(afterglow::ApiConfig&)> breaks[] = {
        [](auto& c) { c.accountId = "acc_"; },
        [](auto& c) { c.accountId = "prd_01jdq8m5x3t0b6s8m4w2c9v7ra"; },
        [](auto& c) { c.productId = "prd_UPPER"; },
        [](auto& c) { c.publishableKey = "agsk_test_secret"; },
        [](auto& c) { c.keys.clear(); },
    };
    for (const auto& brk : breaks) {
        auto broken = config;
        brk(broken);
        CHECK_FALSE(afterglow::validConfig(broken));
    }
    // A live key's client refuses the test server's tokens.
    w.api.addLicense("S");
    config.publishableKey = "agpk_live_fake";
    ApiClient live(config, deviceIdFor(kMachineA), w.api, w.entropy);
    CHECK(live.activate("S", kNow).kind == Answer::Kind::Unreachable);
}

TEST_CASE("client: statuses map to Refused or Unreachable", "[client]") {
    Canned t;
    CountingEntropy e;
    FakeClock server{kNow};
    FakeApi api{server};
    ApiClient c(api.config(), deviceIdFor(kMachineA), t, e);
    t.response = {401, R"({"error":{"type":"auth","code":"DEVICE_CREDENTIAL_INVALID"}})"};
    Answer a = c.deactivate("lic_1", "agdc_x");
    CHECK(a.kind == Answer::Kind::Refused);
    CHECK(a.errorCode == "DEVICE_CREDENTIAL_INVALID");
    CHECK(a.status == 401);
    // The API gives every error a code. A 4xx without one is a proxy's or a firewall's page:
    // no answer about the licence, whatever its status.
    for (const int status : {400, 403, 404, 407}) {
        INFO(status);
        t.response = {status, "<html>Blocked</html>"};
        a = c.validate("lic_1", "", kNow);
        CHECK(a.kind == Answer::Kind::Unreachable);
        CHECK(a.errorCode.empty());
        CHECK(c.activate("SERIAL-1", kNow).kind == Answer::Kind::Unreachable);
    }
    for (const int status : {0, 99, 408, 429, 500, 502, 503}) {
        t.response = {status, R"({"error":{"code":"RATE_LIMITED"}})"};
        INFO(status);
        CHECK(c.validate("lic_1", "", kNow).kind == Answer::Kind::Unreachable);
        CHECK(c.release("lic_1", "agdc_x").kind == Answer::Kind::Unreachable);
    }
    // Unreachable keeps why, when the server said: a 429 is a rate limit whoever sent it.
    t.response = {429, "<html>slow down</html>"};
    a = c.validate("lic_1", "", kNow);
    CHECK(a.kind == Answer::Kind::Unreachable);
    CHECK(a.errorCode == "RATE_LIMITED");
    CHECK(a.status == 429);
    t.response = {503, R"({"error":{"type":"api_error","code":"UNAVAILABLE"}})"};
    CHECK(c.activate("SERIAL-1", kNow).errorCode == "UNAVAILABLE");
    t.response = {0, {}};
    CHECK(c.validate("lic_1", "", kNow).errorCode.empty());
    // The server refusing the build's key says nothing about the licence either.
    for (const auto& [status, code] : {std::pair{401, "INVALID_API_KEY"},
                                       {403, "API_KEY_KIND_NOT_ALLOWED"},
                                       {401, "MISSING_CREDENTIALS"}}) {
        INFO(code);
        t.response = {status, std::string(R"({"error":{"type":"auth","code":")") + code + "\"}}"};
        a = c.validate("lic_1", "", kNow);
        CHECK(a.kind == Answer::Kind::Unreachable);
        CHECK(a.errorCode == code);
        CHECK(c.activate("SERIAL-1", kNow).kind == Answer::Kind::Unreachable);
        CHECK(c.startDeviceGrant().kind == Answer::Kind::Unreachable);
    }
    // A code is capitals, digits and underscores: anything else in its place is dropped.
    t.response = {409, R"({"error":{"code":"Not a code <b>"}})"};
    a = c.deactivate("lic_1", "agdc_x");
    CHECK(a.kind == Answer::Kind::Unreachable); // and with no code, it is no answer of the API's
    CHECK(a.errorCode.empty());
    t.response = {204, {}};
    CHECK(c.release("lic_1", "agdc_x").kind == Answer::Kind::Done);
    CHECK(c.deactivate("lic_1", "agdc_x").kind == Answer::Kind::Done);
    t.response = {200, {}}; // these answer 204; anything else is not a success
    CHECK(c.release("lic_1", "agdc_x").kind == Answer::Kind::Unreachable);
    t.response = {204, {}}; // and a token call needs a 200 with a token
    CHECK(c.validate("lic_1", "", kNow).kind == Answer::Kind::Unreachable);
}

TEST_CASE("client: nothing is sent without a nonce or with a bad licence ID", "[client]") {
    Canned t;
    CountingEntropy e;
    FakeClock server{kNow};
    FakeApi api{server};
    ApiClient c(api.config(), deviceIdFor(kMachineA), t, e);
    e.fail = true;
    CHECK(c.activate("S", kNow).kind == Answer::Kind::NoEntropy);
    CHECK(c.validate("lic_1", "", kNow).kind == Answer::Kind::NoEntropy);
    CHECK(t.sent == 0);
    e.fail = false;
    for (const char* bad :
         {"", "lic_", "lic_../../v1/x", "lic_a/b", "lic_%41", "lic_a.b", "ord_1", "lic_1?x=1"}) {
        INFO(bad);
        CHECK(c.validate(bad, "", kNow).kind == Answer::Kind::Refused);
        CHECK(c.lease(bad, "agdc_x", kNow).kind == Answer::Kind::Refused);
        CHECK(c.borrow(bad, "agdc_x", 0, kNow).kind == Answer::Kind::Refused);
        CHECK(c.release(bad, "agdc_x").kind == Answer::Kind::Refused);
        CHECK(c.deactivate(bad, "agdc_x").kind == Answer::Kind::Refused);
    }
    CHECK(c.borrow("lic_1", "agdc_x", -1, kNow).kind == Answer::Kind::Refused);
    CHECK(t.sent == 0);
}

TEST_CASE("client: optional members are sent only when set", "[client]") {
    Canned t;
    CountingEntropy e;
    FakeClock server{kNow};
    FakeApi api{server};
    ApiClient c(api.config(), deviceIdFor(kMachineA), t, e);
    c.startTrial("", kNow);
    CHECK(field(t.last, "email") == "<absent>");
    c.startTrial("me@example.com", kNow);
    CHECK(field(t.last, "email") == "me@example.com");
    CHECK(parseJson(t.last.body)->member("marketing_consent") == nullptr);
    afterglow::TrialOptions ticked;
    ticked.news = true;
    c.startTrial("me@example.com", kNow, ticked); // the news box, ticked
    const auto sent = parseJson(t.last.body);     // kept: member() points into it
    REQUIRE(sent);
    const auto* news = sent->member("marketing_consent");
    REQUIRE(news != nullptr);
    CHECK(news->boolean);
    c.startTrial("", kNow, ticked); // no address: no consent to send
    CHECK(parseJson(t.last.body)->member("marketing_consent") == nullptr);
    c.borrow("lic_1", "agdc_x", 0, kNow);
    CHECK(parseJson(t.last.body)->member("duration_seconds") == nullptr);
    c.borrow("lic_1", "agdc_x", 3600, kNow);
    CHECK(parseJson(t.last.body)->member("duration_seconds")->text == "3600");
    CHECK(t.last.path == "/v1/client/licenses/lic_1/borrow");
    c.release("lic_1", "agdc_x");
    CHECK(field(t.last, "nonce") == "<absent>");
    CHECK(field(t.last, "device_credential") == "agdc_x");
}

namespace {

/// The request's "device" object member key, or "<absent>".
std::string deviceField(const HttpRequest& r, const char* key) {
    const auto doc = parseJson(r.body);
    REQUIRE(doc);
    const auto* device = doc->member("device");
    if (device == nullptr) {
        return "<absent>";
    }
    return device->stringMember(key).value_or("<absent>");
}

/// A client whose config carries device details.
struct DeviceWorld {
    FakeClock server{kNow};
    FakeApi api{server};
    CountingEntropy entropy;
    ApiConfig config = [this] {
        ApiConfig c = api.config();
        c.device =
            DeviceDetails{"Studio \"Mac\"", "macOS 15.2", "Ableton Live 12", "VST3", "2.4.1"};
        return c;
    }();
    ApiClient client{config, deviceIdFor(kMachineA), api, entropy};
};

} // namespace

TEST_CASE("client: activation and validation say which computer this is", "[client]") {
    DeviceWorld w;
    w.api.addLicense("SERIAL-1");
    const Answer a = w.client.activate("SERIAL-1", kNow);
    REQUIRE(a.kind == Answer::Kind::Token);
    const HttpRequest& act = w.api.requests().back();
    CHECK(deviceField(act, "name") == "Studio \"Mac\"");
    CHECK(deviceField(act, "os") == "macOS 15.2");
    CHECK(deviceField(act, "host") == "Ableton Live 12");
    CHECK(deviceField(act, "format") == "VST3");
    CHECK(deviceField(act, "plugin_version") == "2.4.1");
    CHECK(field(act, "serial") == "SERIAL-1"); // the quote stayed inside the name's string
    w.client.validate(a.claims.sub, a.credential, kNow);
    CHECK(deviceField(w.api.requests().back(), "host") == "Ableton Live 12");
    CHECK(field(w.api.requests().back(), "device_credential") == a.credential);
    w.client.validate(a.claims.sub, "not a credential", kNow); // never sent unless well formed
    CHECK(field(w.api.requests().back(), "device_credential") == "<absent>");
}

TEST_CASE("client: a trial says which computer this is", "[client]") {
    DeviceWorld w;
    w.client.startTrial("me@example.com", kNow);
    const HttpRequest& trial = w.api.requests().back();
    CHECK(trial.path == "/v1/client/trials");
    CHECK(deviceField(trial, "name") == "Studio \"Mac\"");
    CHECK(deviceField(trial, "host") == "Ableton Live 12");
    CHECK(field(trial, "email") == "me@example.com");
}

TEST_CASE("client: no device object when nothing is known, and only the fields that are",
          "[client]") {
    World w;
    w.api.addLicense("S");
    REQUIRE(w.client.activate("S", kNow).kind == Answer::Kind::Token);
    CHECK(deviceField(w.api.requests().back(), "name") == "<absent>");
    CHECK(parseJson(w.api.requests().back().body)->member("device") == nullptr);

    FakeClock server{kNow};
    FakeApi api{server};
    CountingEntropy entropy;
    ApiConfig c = api.config();
    c.device.os = "Windows 11";
    ApiClient client{c, deviceIdFor(kMachineA), api, entropy};
    api.addLicense("S");
    client.activate("S", kNow);
    CHECK(deviceField(api.requests().back(), "os") == "Windows 11");
    CHECK(deviceField(api.requests().back(), "name") == "<absent>");
}

TEST_CASE("client: a long device field is cut, never inside a character", "[client]") {
    FakeClock server{kNow};
    FakeApi api{server};
    CountingEntropy entropy;
    ApiConfig c = api.config();
    std::string name;
    for (int i = 0; i < 150; ++i) {
        name += "\xC3\xA4"; // "ä", two bytes each: 300 bytes
    }
    c.device.name = name;
    ApiClient client{c, deviceIdFor(kMachineA), api, entropy};
    api.addLicense("S");
    client.activate("S", kNow);
    const std::string sent = deviceField(api.requests().back(), "name");
    CHECK(sent.size() == 200);
    CHECK(sent == name.substr(0, 200));
}

TEST_CASE("client: a grant's cancel names it, and a code that isn't one sends nothing",
          "[client]") {
    Canned t;
    CountingEntropy e;
    FakeClock server{kNow};
    FakeApi api{server};
    ApiClient c(api.config(), deviceIdFor(kMachineA), t, e);
    const std::string code = "agdg_" + std::string(32, 'a');
    t.response = {204, {}};
    CHECK(c.cancelDeviceGrant(code));
    CHECK(t.last.path == "/v1/client/device_grants/cancel");
    CHECK(field(t.last, "device_code") == code);
    CHECK(field(t.last, "device_id") == deviceIdFor(kMachineA));
    t.response = {503, {}};
    CHECK_FALSE(c.cancelDeviceGrant(code));
    CHECK_FALSE(c.cancelDeviceGrant("agdg_ two words"));
    CHECK(t.sent == 2);
    const std::string quoted = "agdg_\"},\"device_id\":\"x"; // stays one JSON string
    CHECK_FALSE(c.cancelDeviceGrant(quoted));
    CHECK(field(t.last, "device_code") == quoted);
    CHECK(field(t.last, "device_id") == deviceIdFor(kMachineA));
}

namespace {

/// The request's "keys" member: its strings in order, or {"<absent>"} when there is none.
std::vector<std::string> sentKeys(const HttpRequest& r) {
    const auto doc = parseJson(r.body);
    REQUIRE(doc);
    const auto* keys = doc->member("keys");
    if (keys == nullptr) {
        return {"<absent>"};
    }
    REQUIRE(keys->type == afterglow::detail::JsonValue::Type::Array);
    std::vector<std::string> out;
    for (const auto& k : keys->items) {
        REQUIRE(k.type == afterglow::detail::JsonValue::Type::String);
        out.push_back(k.text);
    }
    return out;
}

const std::vector<std::string> kNoKeys{"<absent>"};

/// A key the build trusts but the fake server never signs with.
afterglow::PublicKey otherKey(std::string id) {
    afterglow::PublicKey k;
    k.id = std::move(id);
    return k;
}

/// A client whose build trusts the fake's key and then the keys named.
struct KeysWorld {
    FakeClock server{kNow};
    FakeApi api{server};
    CountingEntropy entropy;
    ApiConfig config;
    ApiClient client;
    explicit KeysWorld(const std::vector<std::string>& more)
        : config([&] {
              ApiConfig c = api.config();
              for (const auto& id : more) {
                  c.keys.push_back(otherKey(id));
              }
              return c;
          }()),
          client(config, deviceIdFor(kMachineA), api, entropy) {}
};

} // namespace

TEST_CASE("client: activation, validation, trial, lease and borrow name the keys the build trusts",
          "[client]") {
    KeysWorld w({"sgk_next", "sgk_previous"});
    const std::vector<std::string> want{"sgk_test_1", "sgk_next", "sgk_previous"};
    w.api.addLicense("SERIAL-1");
    const Answer a = w.client.activate("SERIAL-1", kNow);
    REQUIRE(a.kind == Answer::Kind::Token);
    CHECK(sentKeys(w.api.requests().back()) == want);
    CHECK(field(w.api.requests().back(), "serial") == "SERIAL-1");
    REQUIRE(w.client.validate(a.claims.sub, a.credential, kNow).kind == Answer::Kind::Token);
    CHECK(sentKeys(w.api.requests().back()) == want);
    REQUIRE(w.client.startTrial("", kNow).kind == Answer::Kind::Token);
    CHECK(w.api.requests().back().path == "/v1/client/trials");
    CHECK(sentKeys(w.api.requests().back()) == want);
    // A floating plugin never validates: its lease and borrow say what it trusts.
    w.client.lease(a.claims.sub, a.credential, kNow);
    CHECK(sentKeys(w.api.requests().back()) == want);
    w.client.borrow(a.claims.sub, a.credential, 3600, kNow);
    CHECK(w.api.requests().back().path == "/v1/client/licenses/" + a.claims.sub + "/borrow");
    CHECK(sentKeys(w.api.requests().back()) == want);
}

TEST_CASE("client: each key once, at most eight, over-long IDs left out", "[client]") {
    const std::string longest(64, 'k');
    std::vector<std::string> more{"sgk_test_1", std::string(65, 'x'), "", longest, "sgk_2"};
    for (int i = 3; i <= 9; ++i) {
        more.push_back("sgk_" + std::to_string(i));
    }
    KeysWorld w(more);
    w.api.addLicense("S");
    REQUIRE(w.client.activate("S", kNow).kind == Answer::Kind::Token); // the fake took it
    const std::vector<std::string> want{"sgk_test_1", longest, "sgk_2", "sgk_3",
                                        "sgk_4",      "sgk_5", "sgk_6", "sgk_7"};
    CHECK(sentKeys(w.api.requests().back()) == want);
}

TEST_CASE("client: a key ID with quotes stays one JSON string", "[client]") {
    const std::string odd = "sgk_\"],\"serial\":\"x";
    KeysWorld w({odd});
    w.api.addLicense("S");
    REQUIRE(w.client.activate("S", kNow).kind == Answer::Kind::Token);
    CHECK(sentKeys(w.api.requests().back()) == std::vector<std::string>{"sgk_test_1", odd});
    CHECK(field(w.api.requests().back(), "serial") == "S");
}

TEST_CASE("client: no keys member when no key ID can be sent", "[client]") {
    Canned t;
    CountingEntropy e;
    FakeClock server{kNow};
    FakeApi api{server};
    ApiConfig c = api.config();
    c.keys.clear();
    ApiClient none(c, deviceIdFor(kMachineA), t, e);
    none.activate("S", kNow);
    CHECK(sentKeys(t.last) == kNoKeys);
    c.keys = {otherKey(std::string(65, 'x')), otherKey("")};
    ApiClient unsendable(c, deviceIdFor(kMachineA), t, e);
    unsendable.validate("lic_1", "agdc_x", kNow);
    CHECK(sentKeys(t.last) == kNoKeys);
    unsendable.startTrial("", kNow);
    CHECK(sentKeys(t.last) == kNoKeys);
    CHECK(field(t.last, "device_id") == deviceIdFor(kMachineA));
}

TEST_CASE("client: a UTC time as the API writes it, and nothing else", "[client]") {
    using afterglow::wire::utcSeconds;
    CHECK(utcSeconds("1970-01-01T00:00:00Z") == 0);
    CHECK(utcSeconds("2026-12-01T00:00:00Z") == 1'796'083'200);
    CHECK(utcSeconds("2028-02-29T00:00:00Z") == 1'835'395'200);
    CHECK(utcSeconds("2026-12-01T13:45:07Z") == 1'796'083'200 + 13 * 3600 + 45 * 60 + 7);
    for (const char* bad :
         {"", "2026-12-01", "2026-12-01T00:00:00", "2026-12-01T00:00:00+01:00",
          "2026-12-01T00:00:00.5Z", "2026-13-01T00:00:00Z", "2026-12-01 00:00:00Z",
          "1969-12-31T23:59:59Z", "2026-12-0xT00:00:00Z"}) {
        INFO(bad);
        CHECK(utcSeconds(bad) == 0);
    }
}
