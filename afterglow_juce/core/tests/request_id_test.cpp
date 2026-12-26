// Every request carries an ID the SDK chose, so diagnostics match the server's log; and the
// SDK knows its own version, the same in all three places it is written.
#include "afterglow/api_client.hpp"
#include "afterglow/version.hpp"
#include "fake_api.hpp"

#include <catch2/catch_test_macros.hpp>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <string>

using afterglow::ApiClient;
using afterglow::HttpRequest;
using afterglow::HttpResponse;
using namespace afterglow::test;

namespace {
constexpr std::int64_t kNow = 1'795'780'800;

class Keeping : public afterglow::Transport {
  public:
    std::vector<HttpRequest> sent;
    HttpResponse send(const HttpRequest& r) override {
        sent.push_back(r);
        return {204, {}};
    }
};

std::string header(const HttpRequest& r) {
    const auto it = r.headers.find(std::string(afterglow::kRequestIdHeader));
    return it == r.headers.end() ? std::string() : it->second;
}

std::string readFile(const char* path) {
    std::ifstream in(path);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}
} // namespace

TEST_CASE("client: every request carries a fresh ID the server keeps", "[client]") {
    Keeping t;
    CountingEntropy e;
    FakeClock server{kNow};
    FakeApi api{server};
    ApiClient c(api.config(), deviceIdFor(kMachineA), t, e);
    c.activate("S", kNow);
    c.validate("lic_1", "agdc_x", kNow);
    c.release("lic_1", "agdc_x");
    REQUIRE(t.sent.size() == 3);
    // The server's own rule for a kept ID is [A-Za-z0-9_-]{1,64}; ours is narrower.
    const std::regex shape("agr_[0-9a-f]{16}");
    std::set<std::string> ids;
    for (const auto& r : t.sent) {
        INFO(r.path);
        CHECK(std::regex_match(header(r), shape));
        ids.insert(header(r));
    }
    CHECK(ids.size() == 3);
    // No entropy: a call that needs no nonce still goes, without an ID.
    e.fail = true;
    c.release("lic_1", "agdc_x");
    REQUIRE(t.sent.size() == 4);
    CHECK(header(t.sent.back()).empty());
}

TEST_CASE("client: every request says which SDK sent it", "[client]") {
    Keeping t;
    CountingEntropy e;
    FakeClock server{kNow};
    FakeApi api{server};
    ApiClient c(api.config(), deviceIdFor(kMachineA), t, e);
    c.activate("S", kNow);
    c.release("lic_1", "agdc_x");
    REQUIRE(t.sent.size() == 2);
    for (const auto& r : t.sent) {
        const auto it = r.headers.find("Afterglow-Sdk");
        REQUIRE(it != r.headers.end());
        CHECK(it->second == afterglow::kSdkVersion);
    }
}

TEST_CASE("the SDK's version is the module's and the project's", "[version]") {
    const std::string v(afterglow::kSdkVersion);
    REQUIRE(std::regex_match(v, std::regex("[0-9]+\\.[0-9]+\\.[0-9]+")));
    const std::string module = readFile(AFTERGLOW_MODULE_HEADER);
    const std::string project = readFile(AFTERGLOW_ROOT_CMAKE);
    REQUIRE_FALSE(module.empty());
    REQUIRE_FALSE(project.empty());
    std::smatch m;
    REQUIRE(std::regex_search(module, m, std::regex("\\n\\s*version:\\s*([0-9.]+)")));
    CHECK(m[1] == v);
    REQUIRE(std::regex_search(project, m, std::regex("project\\(afterglow_sdk VERSION ([0-9.]+)")));
    CHECK(m[1] == v);
}
