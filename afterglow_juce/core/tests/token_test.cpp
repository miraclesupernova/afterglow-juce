// Token verification against the server's vectors (vectors/tokens.tsv, written by the
// server's tests). Every accepted token must give exactly the claims the server encoded, and every
// other token must be refused.
#include "afterglow/token.hpp"
#include "licensing_events.hpp"

#include <catch2/catch_test_macros.hpp>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using afterglow::Claims;
using afterglow::Expect;

namespace {

struct Vectors {
    std::map<std::string, std::string> header;  // "# key<TAB>value" lines
    std::vector<std::vector<std::string>> rows; // name, token, expected
};

// The token column writes CR and LF as <CR> and <LF>.
std::string unescape(std::string s) {
    for (const auto& [from, to] :
         {std::pair<std::string, std::string>{"<CR>", "\r"}, {"<LF>", "\n"}}) {
        for (auto at = s.find(from); at != std::string::npos; at = s.find(from, at + to.size())) {
            s.replace(at, from.size(), to);
        }
    }
    return s;
}

Vectors load() {
    std::ifstream in(std::string(AFTERGLOW_VECTORS_DIR) + "/tokens.tsv");
    REQUIRE(in);
    Vectors v;
    std::string line;
    while (std::getline(in, line)) {
        std::vector<std::string> cols;
        std::stringstream ss(line.rfind("# ", 0) == 0 ? line.substr(2) : line);
        for (std::string col; std::getline(ss, col, '\t');) {
            cols.push_back(col);
        }
        if (line.rfind("# ", 0) == 0) {
            if (cols.size() == 2) {
                v.header[cols[0]] = cols[1];
            }
        } else if (!line.empty()) {
            REQUIRE(cols.size() == 3);
            cols[1] = unescape(cols[1]);
            v.rows.push_back(cols);
        }
    }
    return v;
}

// Percent-encodes text: as the server encodes the owner's claims (claim), or as
// claim_text.tsv writes decoded text (only % and bytes past ~ escaped).
std::string percentEncode(const std::string& text, bool claim) {
    static const char* hex = "0123456789ABCDEF";
    static const std::string kEscaped = "\"%&<>\\";
    std::string out;
    for (const char ch : text) {
        const auto b = static_cast<unsigned char>(ch);
        const bool plain = claim ? b >= 0x20 && b <= 0x7E && kEscaped.find(ch) == std::string::npos
                                 : b != '%' && b <= 0x7E;
        if (plain) {
            out.push_back(ch);
        } else {
            out += {'%', hex[b >> 4], hex[b & 0x0F]};
        }
    }
    return out;
}

// Encodes claims as the server does: claim order fixed, optional claims left out when unset.
std::string serverJson(const Claims& c) {
    auto str = [](const char* k, const std::string& v) {
        return "\"" + std::string(k) + "\":\"" + v + "\"";
    };
    auto num = [](const char* k, std::int64_t v) {
        return "\"" + std::string(k) + "\":" + std::to_string(v);
    };
    auto flag = [](const char* k, bool v) {
        return "\"" + std::string(k) + "\":" + (v ? "true" : "false");
    };
    std::string s = "{" + str("iss", c.iss) + "," + str("sub", c.sub) + "," + str("prd", c.prd) +
                    "," + str("aud", c.aud) + "," + str("mode", c.mode) + "," + str("dev", c.dev) +
                    "," + str("nonce", c.nonce) + "," + flag("valid", c.valid) + "," +
                    str("code", c.code) + "," + num("iat", c.iat) + "," +
                    num("validated_at", c.validatedAt) + "," + num("exp", c.exp);
    if (c.leaseUntil != 0)
        s += "," + num("lease_until", c.leaseUntil);
    if (c.trial)
        s += "," + flag("trial", true);
    if (c.offline)
        s += "," + flag("offline", true);
    if (!c.ent.empty())
        s += "," + str("ent", c.ent);
    if (!c.entUntil.empty())
        s += "," + str("ent_until", c.entUntil);
    if (c.updatesUntil != 0)
        s += "," + num("updates_until", c.updatesUntil);
    if (c.maxMajor != 0)
        s += "," + num("max_major", c.maxMajor);
    if (c.subscription)
        s += "," + flag("subscription", true);
    if (c.paidThrough != 0)
        s += "," + num("paid_through", c.paidThrough);
    if (c.graceUntil != 0)
        s += "," + num("grace_until", c.graceUntil);
    if (c.owned)
        s += "," + flag("owned", true);
    if (c.trialUntil != 0)
        s += "," + num("trial_until", c.trialUntil);
    if (!c.customerName.empty())
        s += "," + str("customer_name", percentEncode(c.customerName, true));
    if (!c.customerEmail.empty())
        s += "," + str("customer_email", percentEncode(c.customerEmail, true));
    if (!c.contentKeys.empty())
        s += "," + str("content_keys", c.contentKeys);
    return s + "}";
}

struct Fixture {
    Vectors v = load();
    std::vector<afterglow::PublicKey> keys;
    std::int64_t now = 0;
    Expect want;

    Fixture() {
        const auto key = afterglow::parsePublicKey(v.header.at("kid"), v.header.at("public_key"));
        REQUIRE(key);
        keys.push_back(*key);
        now = std::stoll(v.header.at("now"));
        want = Expect{v.header.at("expect_sub"), v.header.at("expect_prd"),
                      v.header.at("expect_aud"), v.header.at("expect_mode"),
                      v.header.at("expect_dev"), v.header.at("expect_nonce")};
    }

    const std::string& token(const std::string& name) const {
        for (const auto& r : v.rows) {
            if (r[0] == name) {
                return r[1];
            }
        }
        FAIL("no vector named " << name);
        static const std::string none;
        return none;
    }
};

} // namespace

TEST_CASE("tokens.tsv: accepted tokens give the server's claims, the rest are refused", "[token]") {
    const Fixture f;
    REQUIRE(f.v.rows.size() > 50);
    CHECK(std::stoll(f.v.header.at("max_clock_skew_seconds")) == afterglow::kMaxClockSkewSeconds);
    CHECK(std::stoll(f.v.header.at("max_offline_clock_skew_seconds")) ==
          afterglow::kMaxOfflineClockSkewSeconds);
    int accepted = 0;
    for (const auto& r : f.v.rows) {
        INFO("vector: " << r[0]);
        const auto got = afterglow::verifyFor(r[1], f.keys, f.now, f.want);
        if (r[2] == "INVALID") {
            CHECK_FALSE(got);
        } else {
            REQUIRE(got);
            CHECK(serverJson(*got) == r[2]);
            ++accepted;
        }
    }
    CHECK(accepted == 25);
}

TEST_CASE("the owner's claims read as the server wrote them", "[token]") {
    const Fixture f;
    const auto c = afterglow::verifyFor(f.token("owner"), f.keys, f.now, f.want);
    REQUIRE(c);
    CHECK(c->customerName == "Zo\xC3\xAB \"Zo\" O'Brien & <Co> 100%");
    CHECK(c->customerEmail == "zoe+plugins@example.com");
    const auto plain = afterglow::verifyFor(f.token("valid"), f.keys, f.now, f.want);
    REQUIRE(plain);
    CHECK(plain->customerName.empty());
    CHECK(plain->customerEmail.empty());
}

TEST_CASE("claim_text.tsv: each encoding decodes as the server's, or is refused", "[token]") {
    std::ifstream in(std::string(AFTERGLOW_VECTORS_DIR) + "/claim_text.tsv");
    REQUIRE(in);
    int cases = 0;
    for (std::string line; std::getline(in, line);) {
        if (line.rfind("# ", 0) == 0) {
            continue;
        }
        const auto tab = line.find('\t');
        REQUIRE(tab != std::string::npos);
        std::string encoded = line.substr(0, tab);
        if (encoded == "<DEL>") {
            encoded = "\x7F";
        }
        const std::string want = line.substr(tab + 1);
        INFO("encoded: " << encoded);
        const auto got = afterglow::claimText(encoded);
        if (want == "INVALID") {
            CHECK_FALSE(got);
        } else {
            REQUIRE(got);
            CHECK(percentEncode(*got, false) == want);
        }
        ++cases;
    }
    CHECK(cases >= 19);
}

TEST_CASE("a stored token is checked without a nonce, never without its licence", "[token]") {
    const Fixture f;
    Expect stored = f.want;
    stored.nonce.clear();
    CHECK(afterglow::verifyFor(f.token("another request"), f.keys, f.now, stored));
    stored.licenseId.clear();
    CHECK_FALSE(afterglow::verifyFor(f.token("valid"), f.keys, f.now, stored));
}

TEST_CASE("an activation answer is checked without a licence, only against its request",
          "[token]") {
    const Fixture f;
    Expect activating = f.want;
    activating.licenseId.clear();
    const auto found = afterglow::verifyFor(f.token("valid"), f.keys, f.now, activating);
    REQUIRE(found);
    CHECK(found->sub == f.want.licenseId);
    const auto notFound = afterglow::verifyFor(f.token("no license"), f.keys, f.now, activating);
    REQUIRE(notFound);
    CHECK(notFound->sub.empty());
    CHECK_FALSE(afterglow::verifyFor(f.token("another request"), f.keys, f.now, activating));
    Expect other = activating;
    other.productId = "prd_01jdq8m5x3t0b6s8m4w2c9v7rb";
    CHECK_FALSE(afterglow::verifyFor(f.token("valid"), f.keys, f.now, other));
}

TEST_CASE("expiry is exclusive and the skew is inclusive", "[token]") {
    const Fixture f;
    const auto c = afterglow::verifyFor(f.token("valid"), f.keys, f.now, f.want);
    REQUIRE(c);
    CHECK(afterglow::verifyFor(f.token("valid"), f.keys, c->exp - 1, f.want));
    CHECK_FALSE(afterglow::verifyFor(f.token("valid"), f.keys, c->exp, f.want));
    CHECK(afterglow::verifyFor(f.token("valid"), f.keys, c->iat - afterglow::kMaxClockSkewSeconds,
                               f.want));
    CHECK_FALSE(afterglow::verifyFor(f.token("valid"), f.keys,
                                     c->iat - afterglow::kMaxClockSkewSeconds - 1, f.want));
}

TEST_CASE("a token a second from its end verifies, and only the code VALID grants", "[token]") {
    const Fixture f;
    const auto last =
        afterglow::verifyFor(f.token("expires a second from now"), f.keys, f.now, f.want);
    REQUIRE(last);
    CHECK_FALSE(
        afterglow::verifyFor(f.token("expires a second from now"), f.keys, f.now + 1, f.want));
    const auto mixed =
        afterglow::verifyFor(f.token("valid with another code"), f.keys, f.now, f.want);
    REQUIRE(mixed);
    CHECK(mixed->valid);
    CHECK_FALSE(afterglow::detail::isValid(*mixed)); // valid: true alone grants nothing
    CHECK(afterglow::detail::eventFor(*mixed, false, true, 0).kind ==
          afterglow::EventKind::NotActivated);
}

TEST_CASE("a token is refused without its key", "[token]") {
    const Fixture f;
    CHECK_FALSE(afterglow::verifyFor(f.token("valid"), {}, f.now, f.want));
    auto renamed = f.keys;
    renamed[0].id = "sgk_other";
    CHECK_FALSE(afterglow::verifyFor(f.token("valid"), renamed, f.now, f.want));
    auto flipped = f.keys;
    flipped[0].key[0] ^= 1;
    CHECK_FALSE(afterglow::verifyFor(f.token("valid"), flipped, f.now, f.want));
}

TEST_CASE("public keys parse only as 32 canonical bytes with a valid ID", "[token]") {
    const Fixture f;
    const auto& pub = f.v.header.at("public_key");
    CHECK(afterglow::parsePublicKey("sgk_1", pub));
    CHECK_FALSE(afterglow::parsePublicKey("", pub));
    CHECK_FALSE(afterglow::parsePublicKey("sgk 1", pub));
    CHECK_FALSE(afterglow::parsePublicKey("sgk_1", pub + "="));
    CHECK_FALSE(afterglow::parsePublicKey("sgk_1", pub.substr(0, pub.size() - 4)));
}
