// Offline files against the server's vectors (vectors/offline.tsv, written by the server's
// tests).
#include "afterglow/offline_file.hpp"
#include "vectors.hpp"

namespace {
// The server's JSON for a request: keys sorted, no spaces, empty details left out. The vectors'
// values need no escaping (no quotes, backslashes, controls or HTML characters).
std::string requestJson(const afterglow::DeviceRequest& r) {
    const std::pair<std::string_view, const std::string*> fields[] = {
        {"computer", &r.device.name},
        {"device", &r.deviceId},
        {"format", &r.device.format},
        {"host", &r.device.host},
        {"nonce", &r.nonce},
        {"os", &r.device.os},
        {"plugin_version", &r.device.pluginVersion},
        {"product", &r.productId}};
    std::string out;
    for (const auto& [key, value] : fields) {
        if (!value->empty()) {
            out += (out.empty() ? "{\"" : ",\"") + std::string(key) + "\":\"" + *value + "\"";
        }
    }
    return out + "}";
}
std::string licenseJson(const afterglow::LicenseFile& f) {
    return R"({"credential":")" + f.credential + R"(","token":")" + f.token + R"("})";
}
} // namespace

TEST_CASE("offline.tsv: requests and licence files read as the server reads them", "[offline]") {
    int read = 0, refused = 0;
    for (const auto& r : vectors::rows("offline.tsv", 4)) {
        INFO(r[0] << ": " << r[1]);
        const auto text = vectors::unescape(r[2]);
        std::optional<std::string> got;
        if (r[0] == "request") {
            const auto req = afterglow::parseDeviceRequest(text);
            got = req ? std::optional<std::string>(requestJson(*req)) : std::nullopt;
        } else {
            REQUIRE(r[0] == "license");
            const auto file = afterglow::parseLicenseFile(text);
            got = file ? std::optional<std::string>(licenseJson(*file)) : std::nullopt;
        }
        if (r[3] == "ERROR") {
            CHECK_FALSE(got);
            ++refused;
        } else {
            REQUIRE(got);
            CHECK(*got == r[3]);
            ++read;
        }
    }
    CHECK(read >= 10);
    CHECK(refused >= 40);
}

TEST_CASE("the plugin writes a request exactly as the server writes one", "[offline]") {
    int written = 0;
    for (const auto& r : vectors::rows("offline.tsv", 4)) {
        if (r[0] == "request" && (r[1] == "as written" || r[1] == "with the computer")) {
            INFO(r[1]);
            const auto text = vectors::unescape(r[2]);
            const auto req = afterglow::parseDeviceRequest(text);
            REQUIRE(req);
            CHECK(afterglow::deviceRequestText(*req) == text);
            ++written;
        }
    }
    CHECK(written == 2);
}

TEST_CASE("the computer's details are encoded, cleaned and cut as the server reads them",
          "[offline]") {
    afterglow::DeviceRequest req{"prd_1", "agd1_9f86d081884c7d65", "0123456789abcdef", {}};
    req.device.name = "Mira\xE2\x80\x99s St\xC3\xBC"
                      "dio 100%\n";
    req.device.host = "Logic Pro: X";
    const auto text = afterglow::deviceRequestText(req);
    CHECK(text.find("\nComputer: Mira%E2%80%99s St%C3%BC"
                    "dio 100%25\n") != std::string::npos);
    CHECK(text.find("\nHost: Logic Pro: X\n") != std::string::npos);
    CHECK(text.find("OS:") == std::string::npos);
    const auto back = afterglow::parseDeviceRequest(text);
    REQUIRE(back);
    CHECK(back->device.name == "Mira\xE2\x80\x99s St\xC3\xBC"
                               "dio 100%");
    std::string longName = "x";
    for (int i = 0; i < 150; ++i) {
        longName += "\xC3\xBC";
    }
    req.device = {};
    req.device.name = longName; // 301 bytes: cut to 199, before the character that won't fit
    const auto cut = afterglow::parseDeviceRequest(afterglow::deviceRequestText(req));
    REQUIRE(cut);
    CHECK(cut->device.name.size() == 199);
}

TEST_CASE("a request names the SDK that wrote it", "[offline]") {
    afterglow::DeviceRequest req{
        "prd_1", "agp1_9f86d081884c7d65", "0123456789abcdef", {}, "0.12.0"};
    const auto text = afterglow::deviceRequestText(req);
    CHECK(text.find("\nSDK: 0.12.0\n") != std::string::npos);
    const auto back = afterglow::parseDeviceRequest(text);
    REQUIRE(back);
    CHECK(back->sdkVersion == "0.12.0");
    CHECK(back->deviceId == req.deviceId);
}

TEST_CASE("an oversized file is refused before it is read", "[offline]") {
    const afterglow::DeviceRequest req{"prd_1", "agd1_9f86d081884c7d65", "0123456789abcdef", {}};
    const auto text = afterglow::deviceRequestText(req);
    CHECK(afterglow::parseDeviceRequest(text));
    const std::string padding(afterglow::kMaxOfflineFileBytes - text.size(), ' ');
    CHECK(afterglow::parseDeviceRequest(padding + text));
    CHECK_FALSE(afterglow::parseDeviceRequest(" " + padding + text));
}
