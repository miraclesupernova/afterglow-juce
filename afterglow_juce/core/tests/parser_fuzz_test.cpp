// The parsers that read what a plugin can't trust (a signed token, its claims, the licence
// file, an offline file, a typed serial, any JSON answer) on damaged input: real input cut,
// grown, spliced and with bytes changed at random. The seed is fixed, so a failure repeats.
// Whatever the bytes: no crash, nothing accepted that was not signed, and what is accepted
// reads the same when written again. Built with sanitizers (the asan preset), a stray read
// or an overflow fails here.
#include "afterglow/license_cache.hpp"
#include "afterglow/offline_file.hpp"
#include "afterglow/serial.hpp"
#include "afterglow/token.hpp"
#include "base64url.hpp"
#include "claims_json.hpp"
#include "json.hpp"
#include "machine.hpp"

#include <catch2/catch_test_macros.hpp>
#include <random>
#include <string>
#include <vector>

using namespace afterglow;
using namespace afterglow::test;

namespace {

constexpr int kRounds = 4000;

/// text changed one way or another, so most results differ from it by a little.
std::string mutated(std::string text, const std::vector<std::string>& others, std::mt19937& rng) {
    const auto below = [&rng](std::size_t n) {
        return n == 0 ? std::size_t{0} : std::uniform_int_distribution<std::size_t>(0, n - 1)(rng);
    };
    static const std::string kInteresting = "\"\\{}[]:,.-_=\r\n\t %0123456789eE+-\x7F\x80\xFF";
    const int edits = 1 + static_cast<int>(below(3));
    for (int i = 0; i < edits; ++i) {
        switch (below(8)) {
        case 0: // cut short
            text.resize(below(text.size() + 1));
            break;
        case 1: // a byte set to anything
            if (!text.empty()) {
                text[below(text.size())] = static_cast<char>(below(256));
            }
            break;
        case 2: // a byte that means something to a parser
            if (!text.empty()) {
                text[below(text.size())] = kInteresting[below(kInteresting.size())];
            }
            break;
        case 3: // a byte inserted
            text.insert(text.begin() + static_cast<std::ptrdiff_t>(below(text.size() + 1)),
                        kInteresting[below(kInteresting.size())]);
            break;
        case 4: // a byte removed
            if (!text.empty()) {
                text.erase(below(text.size()), 1);
            }
            break;
        case 5: { // a stretch repeated
            const std::size_t at = below(text.size() + 1);
            const std::size_t n = below(64);
            text.insert(at, text.substr(at, n));
            break;
        }
        case 6: { // spliced with another input
            const std::string& other = others[below(others.size())];
            text = text.substr(0, below(text.size() + 1)) + other.substr(below(other.size() + 1));
            break;
        }
        default: // a bit flipped
            if (!text.empty()) {
                const std::size_t at = below(text.size());
                text[at] = static_cast<char>(static_cast<unsigned char>(text[at]) ^
                                             static_cast<unsigned char>(1U << below(8)));
            }
            break;
        }
    }
    return text;
}

/// A world with one licence activated, for real signed tokens and files.
struct Signed {
    World w;
    Machine& m = w.machine();
    std::unique_ptr<Format> f = m.format();
    std::string token;
    std::string payload;

    Signed() {
        w.api.addLicense("SERIAL-1").ownerClaims =
            R"(,"customer_name":"Mira%20K","customer_email":"mira@example.com")";
        (*f)->load(w.ms);
        REQUIRE((*f)->activate("SERIAL-1", w.ms).kind == Outcome::Kind::Ok);
        token = decodeLicenseCache(*m.file->blob)->token;
        const auto dot = token.find('.');
        const auto raw = detail::base64urlDecode(token.substr(dot + 1, token.rfind('.') - dot - 1));
        REQUIRE(raw);
        payload = *raw;
    }
};

} // namespace

TEST_CASE("fuzz: no token but the signed one verifies", "[fuzz]") {
    Signed s;
    const auto keys = s.w.api.config().keys;
    const std::int64_t now = s.w.server.nowUnixSeconds();
    REQUIRE(verifyToken(s.token, keys, now));
    // A token signed by the same key over other claims: splicing the two must give nothing.
    const std::string other = s.w.api.sign(R"({"iss":"afterglow","sub":"lic_x"})");
    std::mt19937 rng(0xA57E12U);
    int same = 0;
    for (int i = 0; i < kRounds; ++i) {
        const std::string t = mutated(s.token, {s.token, other}, rng);
        if (t == s.token) {
            ++same;
            continue;
        }
        INFO("round " << i);
        REQUIRE_FALSE(verifyToken(t, keys, now));
        REQUIRE_FALSE(verifyFresh(t, keys, Expect{}));
        REQUIRE_FALSE(issuedAhead(t, keys, now - 10 * kDay, Expect{}));
    }
    CHECK(same < kRounds / 10);
}

TEST_CASE("fuzz: claims and JSON read any bytes", "[fuzz]") {
    Signed s;
    REQUIRE(detail::parseClaims(s.payload));
    const std::vector<std::string> seeds{
        s.payload,
        R"({"a":[1,2,{"b":null,"c":true,"d":-1.5e3}],"e":"x\u00e9\n","f":{}})",
        R"({"error":{"type":"auth","code":"INVALID_API_KEY","message":"no"}})",
        R"({"code":"AVAILABLE","update":{"version":"1.4.0","notes":"x","installer":{"size":12}}})",
    };
    std::mt19937 rng(0xC1A1B5U);
    int parsed = 0;
    for (int i = 0; i < kRounds; ++i) {
        const std::string text =
            mutated(seeds[static_cast<std::size_t>(i) % seeds.size()], seeds, rng);
        INFO("round " << i);
        const auto claims = detail::parseClaims(text);
        if (claims) {
            // What it read once, it reads again: nothing depends on what lay beyond the text.
            const auto again = detail::parseClaims(std::string(text));
            REQUIRE(again);
            CHECK(again->sub == claims->sub);
            CHECK(again->exp == claims->exp);
        }
        if (const auto doc = detail::parseJson(text)) {
            ++parsed;
            (void)doc->stringMember("code");
            (void)doc->member("error");
        }
    }
    CHECK(parsed > 0);
    // Nesting has a limit, however deep the text goes: no stack to run out of.
    for (const char open : {'[', '{'}) {
        std::string deep;
        for (int i = 0; i < 200'000; ++i) {
            deep += open;
            if (open == '{') {
                deep += "\"a\":";
            }
        }
        CHECK_FALSE(detail::parseJson(deep));
        CHECK_FALSE(detail::parseClaims(deep));
    }
}

TEST_CASE("fuzz: the licence file reads any bytes, and what it reads it writes again", "[fuzz]") {
    Signed s;
    LicenseCache full{"lic_01j00000000000000000000000",
                      "agdc_abcdefghijklmnopqrstuvwxyz234567",
                      s.token,
                      1'795'780'800,
                      true,
                      "bm9uY2Vub25jZW5vbmNl"};
    full.borrowedUntil = 1'796'000'000;
    const std::vector<std::string> seeds{*s.m.file->blob, *encodeLicenseCache(full)};
    std::mt19937 rng(0xF11E5U);
    int read = 0;
    for (int i = 0; i < kRounds; ++i) {
        const std::string bytes =
            mutated(seeds[static_cast<std::size_t>(i) % seeds.size()], seeds, rng);
        INFO("round " << i);
        const auto cache = decodeLicenseCache(bytes);
        if (!cache) {
            continue;
        }
        ++read;
        const auto written = encodeLicenseCache(*cache);
        if (!written) {
            continue; // read leniently, refused on writing: never written back as it is
        }
        const auto back = decodeLicenseCache(*written);
        REQUIRE(back);
        CHECK(back->licenseId == cache->licenseId);
        CHECK(back->credential == cache->credential);
        CHECK(back->token == cache->token);
        CHECK(back->highWater == cache->highWater);
        CHECK(back->floating == cache->floating);
        CHECK(back->released == cache->released);
        CHECK(back->borrowedUntil == cache->borrowedUntil);
        CHECK(back->offlineRequest == cache->offlineRequest);
    }
    CHECK(read > 0);
    CHECK_FALSE(decodeLicenseCache(std::string(kMaxLicenseCacheBytes + 1, 'a')));
}

TEST_CASE("fuzz: offline files read any bytes", "[fuzz]") {
    Signed s;
    auto other = s.w.machine(kMachineB).format();
    (*other)->load(s.w.ms);
    const std::string request = (*other)->offlineRequest(s.w.ms).text;
    REQUIRE(parseDeviceRequest(request));
    const std::string file = s.w.api.offlineLicenseFile("SERIAL-1", request, 30 * kDay);
    REQUIRE(parseLicenseFile(file));
    const std::vector<std::string> seeds{request, file};
    std::mt19937 rng(0x0FF11E5U);
    int requests = 0, files = 0;
    for (int i = 0; i < kRounds; ++i) {
        const std::string text =
            mutated(seeds[static_cast<std::size_t>(i) % seeds.size()], seeds, rng);
        INFO("round " << i);
        if (const auto r = parseDeviceRequest(text)) {
            ++requests;
            // A request it reads is one it would write: the same again from its own text.
            const auto again = parseDeviceRequest(deviceRequestText(*r));
            REQUIRE(again);
            CHECK(again->productId == r->productId);
            CHECK(again->deviceId == r->deviceId);
            CHECK(again->nonce == r->nonce);
        }
        if (const auto l = parseLicenseFile(text)) {
            ++files;
            CHECK_FALSE(l->credential.empty());
            CHECK_FALSE(l->token.empty());
        }
    }
    CHECK(requests > 0);
    CHECK(files > 0);
}

TEST_CASE("fuzz: a serial's canonical form parses to itself", "[fuzz]") {
    const std::vector<std::string> seeds{"AGW-00000-00000-00000-00000",
                                         "agw 7k3m9 p2qx4 rt8vw 1hj6w", "  SERIAL-1\t",
                                         "XXXX-YYYY-ZZZZ",
                                         "\xC2\xA0"
                                         "AGW-ABCDE"};
    std::mt19937 rng(0x5E21A1U);
    int ok = 0;
    for (int i = 0; i < kRounds; ++i) {
        const std::string text =
            mutated(seeds[static_cast<std::size_t>(i) % seeds.size()], seeds, rng);
        INFO("round " << i);
        const ParsedSerial p = parseSerial(text);
        if (!p.ok()) {
            CHECK(p.canonical.empty());
            continue;
        }
        ++ok;
        CHECK_FALSE(p.canonical.empty());
        const ParsedSerial again = parseSerial(p.canonical);
        REQUIRE(again.ok());
        CHECK(again.canonical == p.canonical);
        CHECK(again.format == p.format);
    }
    CHECK(ok > 0);
}
