// Sealed content: the shared vectors (the server's claims, the CLI's files), and what the
// licence in hand opens as it comes, goes and changes.
#include "afterglow/content.hpp"
#include "base64url.hpp"
#include "machine.hpp"
#include "vectors.hpp"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <fstream>
#include <map>

using afterglow::ContentKey;
using afterglow::Outcome;
using Status = afterglow::OpenedContent::Status;
using S = afterglow::LicenseState;
using namespace afterglow::test;

namespace {

ContentKey keyOf(const std::string& base64url) {
    const auto raw = afterglow::detail::base64urlDecode(base64url);
    REQUIRE(raw);
    REQUIRE(raw->size() == sizeof(ContentKey));
    ContentKey key{};
    std::copy(raw->begin(), raw->end(), reinterpret_cast<char*>(key.data()));
    return key;
}

/// The rows of content.tsv of one kind: each kind has its own number of columns.
std::vector<std::vector<std::string>> contentRows(const std::string& kind) {
    std::ifstream in(std::string(AFTERGLOW_VECTORS_DIR) + "/content.tsv");
    REQUIRE(in);
    std::vector<std::vector<std::string>> out;
    for (std::string line; std::getline(in, line);) {
        if (line.rfind(kind + "\t", 0) != 0) {
            continue;
        }
        std::vector<std::string> cols(1);
        for (const char c : line) {
            if (c == '\t') {
                cols.emplace_back();
            } else {
                cols.back().push_back(c);
            }
        }
        out.push_back(cols);
    }
    REQUIRE_FALSE(out.empty());
    return out;
}

std::vector<ContentKey> vectorKeys() {
    std::vector<ContentKey> keys;
    for (const auto& row : contentRows("key")) {
        keys.push_back(keyOf(row.at(4)));
    }
    return keys;
}

const ContentKey kKeyA = [] {
    ContentKey k{};
    k.fill(0xA1);
    return k;
}();
const ContentKey kKeyB = [] {
    ContentKey k{};
    k.fill(0xB2);
    return k;
}();

Status open(Format& f, const std::string& sealed) {
    return afterglow::openContent(f->contentKeys(), sealed.data(), sealed.size()).status;
}

struct Sold {
    World w;
    Machine& m = w.machine();
    std::string file = sealedContent(kKeyA, "wavetable");

    explicit Sold(bool floating = false) {
        w.api.contentKeys = {kKeyA};
        w.api.addLicense("SERIAL-1", floating);
    }
    std::unique_ptr<Format> loaded(Machine& on) {
        auto f = on.format();
        (*f)->load(w.ms);
        return f;
    }
    std::unique_ptr<Format> activated() {
        auto f = loaded(m);
        REQUIRE((*f)->activate("SERIAL-1", w.ms).kind == Outcome::Kind::Ok);
        return f;
    }
};

} // namespace

TEST_CASE("content: a key's ID is the console's and the CLI's", "[content][vectors]") {
    for (const auto& row : contentRows("key")) {
        CHECK(afterglow::contentKeyId(keyOf(row.at(4))) == row.at(3));
    }
}

TEST_CASE("content: the server's sealed keys open for their device only", "[content][vectors]") {
    for (const auto& row : contentRows("claim")) {
        INFO(row.at(1));
        REQUIRE(row.size() == 8);
        std::string got;
        for (const auto& k : afterglow::unsealContentKeys(row[6], row[2], row[3], row[4], row[5])) {
            got += (got.empty() ? "" : ",") +
                   afterglow::detail::base64urlEncode(
                       std::string_view(reinterpret_cast<const char*>(k.data()), k.size()));
        }
        CHECK(got == (row[7] == "INVALID" ? "" : row[7]));
    }
    CHECK(afterglow::unsealContentKeys("", "agdc_x", "l", "p", "d").empty());
    const auto good = contentRows("claim").front();
    CHECK(afterglow::unsealContentKeys(good[6], "", good[3], good[4], good[5]).empty());
    CHECK(afterglow::unsealContentKeys(good[6], std::string(65, 'a'), good[3], good[4], good[5])
              .empty());
}

TEST_CASE("content: the CLI's files open, and nothing else does", "[content][vectors]") {
    const auto keys = vectorKeys();
    const std::map<std::string, Status> refused{{"NO_KEY", Status::NoKey},
                                                {"DAMAGED", Status::Damaged}};
    for (const auto& row : contentRows("file")) {
        INFO(row.at(1));
        const auto file = afterglow::detail::base64urlDecode(row.at(2));
        REQUIRE(file);
        const auto got = afterglow::openContent(keys, file->data(), file->size());
        const std::string opened = "opened:";
        if (row.at(3).rfind(opened, 0) == 0) {
            CHECK(got.status == Status::Opened);
            CHECK(std::string(got.bytes.begin(), got.bytes.end()) ==
                  afterglow::detail::base64urlDecode(row[3].substr(opened.size())).value());
            CHECK(afterglow::openContent({}, file->data(), file->size()).status == Status::Locked);
        } else {
            CHECK(got.status == refused.at(row[3]));
            CHECK(got.bytes.empty());
        }
    }
    CHECK(afterglow::openContent(keys, nullptr, 0).status == Status::Damaged);
}

TEST_CASE("content: opens with a licence, and offline after the next launch", "[content]") {
    Sold t;
    auto f = t.loaded(t.m);
    CHECK(open(*f, t.file) == Status::Locked);
    REQUIRE((*f)->activate("SERIAL-1", t.w.ms).kind == Outcome::Kind::Ok);
    CHECK(open(*f, t.file) == Status::Opened);
    CHECK(open(*f, sealedContent(kKeyB, "x")) == Status::NoKey);
    t.w.api.down = true;
    t.w.pass(3 * kDay);
    const auto next = t.loaded(t.m);
    CHECK(next->state() == S::Licensed);
    CHECK(open(*next, t.file) == Status::Opened);
    t.w.pass(15 * kDay); // past the grace: no session may start, and no content opens
    CHECK(open(*t.loaded(t.m), t.file) == Status::Locked);
}

TEST_CASE("content: a refused licence brings no keys, a reinstated one does", "[content]") {
    Sold t;
    auto f = t.activated();
    auto& licence = t.w.api.license((*f)->licenseId());
    licence.code = "REVOKED";
    (*f)->check(t.w.ms);
    REQUIRE(f->state() == S::Revoked);
    CHECK((*f)->contentKeys().empty());
    CHECK(open(*t.loaded(t.m), t.file) == Status::Locked);
    licence.code = "VALID";
    (*f)->check(t.w.ms);
    CHECK(open(*f, t.file) == Status::Opened);
}

TEST_CASE("content: a new key reaches a computer beside the old one", "[content]") {
    Sold t;
    auto f = t.activated();
    t.w.api.contentKeys = {kKeyB, kKeyA};
    (*f)->check(t.w.ms);
    CHECK(open(*f, t.file) == Status::Opened);
    CHECK(open(*f, sealedContent(kKeyB, "x")) == Status::Opened);
    t.w.api.contentKeys = {kKeyB}; // the old one withdrawn
    (*f)->check(t.w.ms);
    CHECK(open(*f, t.file) == Status::NoKey);
}

TEST_CASE("content: a floating seat brings the keys, with each lease and borrow", "[content]") {
    Sold t(true);
    auto f = t.activated();
    REQUIRE(f->state() == S::FloatingLeased);
    CHECK(open(*f, t.file) == Status::Opened);
    REQUIRE((*f)->borrow(kDay, t.w.ms).kind == Outcome::Kind::Ok);
    t.w.api.down = true;
    t.w.pass(kHour);
    CHECK(open(*t.loaded(t.m), t.file) == Status::Opened); // borrowed, offline
    t.w.api.down = false;
    REQUIRE((*f)->release(t.w.ms).kind == Outcome::Kind::Ok);
    CHECK(open(*f, t.file) == Status::Locked);
}

TEST_CASE("content: an offline licence file brings the keys", "[content]") {
    Sold t;
    t.w.api.down = true;
    auto f = t.loaded(t.m);
    const auto request = (*f)->offlineRequest(t.w.ms);
    const auto text = t.w.api.offlineLicenseFile("SERIAL-1", request.text, 365 * kDay);
    REQUIRE((*f)->importLicenseFile(text, t.w.ms).kind == Outcome::Kind::Ok);
    t.w.pass(200 * kDay);
    CHECK(open(*t.loaded(t.m), t.file) == Status::Opened);
    // Online for an afternoon, after the seller added a key: the file's token stays in hand,
    // and the new key arrives all the same.
    t.w.api.down = false;
    t.w.api.contentKeys = {kKeyB, kKeyA};
    (*f)->check(t.w.ms);
    REQUIRE((*f)->claims()->offline);
    CHECK(open(*f, sealedContent(kKeyB, "x")) == Status::Opened);
}

// Two users of one computer share its one activation, whose credential is the later one's: the
// first user's answers stay valid and come without keys, which must take none away.
TEST_CASE("content: another user's activation takes no content away", "[content]") {
    Sold t;
    auto first = t.activated();
    Machine& other = t.w.machine(); // the same computer, another user's licence file
    auto second = t.loaded(other);
    REQUIRE((*second)->activate("SERIAL-1", t.w.ms).kind == Outcome::Kind::Ok);
    (*first)->check(t.w.ms);
    REQUIRE((*first)->claims()->contentKeys.empty());
    CHECK(first->state() == S::Licensed);
    CHECK(open(*first, t.file) == Status::Opened);
    CHECK(open(*t.loaded(t.w.machines.front()), t.file) == Status::Opened); // and next launch
}

TEST_CASE("content: every format of the plugin opens it", "[content]") {
    Sold t;
    auto au = t.loaded(t.m);
    auto vst3 = t.activated();
    (*au)->tick(t.w.ms);
    CHECK(open(*au, t.file) == Status::Opened);
    REQUIRE((*vst3)->deactivate(t.w.ms).kind == Outcome::Kind::Ok);
    CHECK(open(*vst3, t.file) == Status::Locked);
    (*au)->tick(t.w.ms);
    CHECK(open(*au, t.file) == Status::Locked);
}

// Another format on an older SDK rewrites the licence file without the line it doesn't know:
// the token it keeps still brings the keys.
TEST_CASE("content: a licence file without the Content-Keys line", "[content]") {
    Sold t;
    t.activated();
    auto& bytes = t.m.file->blob;
    REQUIRE(bytes);
    const auto at = bytes->find("Content-Keys: ");
    REQUIRE(at != std::string::npos);
    bytes->erase(at, bytes->find('\n', at) + 1 - at);
    CHECK(open(*t.loaded(t.m), t.file) == Status::Opened);
}
