// Two plugins of one seller, built on different SDK versions, share one licence file: the older
// one keeps what the newer one wrote.
#include "afterglow/license_cache.hpp"
#include "machine.hpp"

#include <catch2/catch_test_macros.hpp>

using afterglow::LicenseState;
using afterglow::Outcome;
using afterglow::test::kDay;
using afterglow::test::World;

namespace {
bool holds(const afterglow::test::Machine& m, const std::string& line) {
    return m.file->blob && m.file->blob->find(line) != std::string::npos;
}
} // namespace

TEST_CASE("a line this SDK doesn't know survives its saves", "[licensing][file]") {
    World w;
    auto& m = w.machine();
    w.api.addLicense("S");
    w.api.addLicense("T");
    auto f = m.format();
    (*f)->load(w.ms);
    REQUIRE((*f)->activate("S", w.ms).kind == Outcome::Kind::Ok);
    *m.file->blob += "Future-Key: kept\n";

    auto g = m.format();
    (*g)->load(w.ms);
    const int writes = m.file->writes;
    w.pass(2 * kDay);
    (*g)->tick(w.ms);
    REQUIRE(m.file->writes > writes);
    CHECK(holds(m, "Future-Key: kept\n"));

    REQUIRE((*g)->offlineRequest(w.ms).outcome.kind == Outcome::Kind::Ok);
    CHECK(holds(m, "Future-Key: kept\n"));

    REQUIRE((*g)->activate("T", w.ms).kind == Outcome::Kind::Ok);
    CHECK_FALSE(holds(m, "Future-Key")); // it was about the other seat
}

TEST_CASE("the newest of a line this SDK doesn't know is the one kept", "[licensing][file]") {
    World w;
    auto& m = w.machine();
    w.api.addLicense("S");
    auto f = m.format();
    (*f)->load(w.ms);
    REQUIRE((*f)->activate("S", w.ms).kind == Outcome::Kind::Ok);
    *m.file->blob += "Future-Key: old\n"; // written while f runs, about the token it holds
    w.pass(2 * kDay);
    (*f)->tick(w.ms);
    CHECK(holds(m, "Future-Key: old\n"));
}

TEST_CASE("a file of a newer version is not written over by a request", "[licensing][file]") {
    World w;
    auto& m = w.machine();
    w.api.addLicense("S");
    auto f = m.format();
    (*f)->load(w.ms);
    REQUIRE((*f)->activate("S", w.ms).kind == Outcome::Kind::Ok);
    auto& blob = *m.file->blob;
    blob.replace(blob.find("Version: 1"), 10, "Version: 2");
    const std::string newer = blob;

    auto g = m.format();
    (*g)->load(w.ms);
    CHECK(g->state() != LicenseState::Licensed);
    const auto request = (*g)->offlineRequest(w.ms);
    CHECK(request.outcome.kind == Outcome::Kind::Ok);
    CHECK(request.outcome.code == afterglow::outcome::kNotSaved);
    CHECK_FALSE(request.text.empty());
    CHECK(*m.file->blob == newer);

    // A licence taken here is the customer's word, and does replace it.
    REQUIRE((*g)->activate("S", w.ms).kind == Outcome::Kind::Ok);
    CHECK(holds(m, "Version: 1\n"));
}

TEST_CASE("unknown lines round-trip, and give way when the file would be too big", "[cache]") {
    afterglow::LicenseCache c;
    c.offlineRequest = "0123456789abcdef";
    c.unknown = {"Alpha: 1", "Beta: two words"};
    const auto bytes = afterglow::encodeLicenseCache(c);
    REQUIRE(bytes);
    const auto back = afterglow::decodeLicenseCache(*bytes);
    REQUIRE(back);
    CHECK(back->unknown == c.unknown);

    c.unknown = {"Big: " + std::string(70'000, 'x')};
    const auto without = afterglow::encodeLicenseCache(c);
    REQUIRE(without);
    CHECK(without->find("Big: ") == std::string::npos);
}

TEST_CASE("only a later version is a newer file", "[cache]") {
    afterglow::LicenseCache c;
    c.offlineRequest = "0123456789abcdef";
    std::string text = *afterglow::encodeLicenseCache(c);
    CHECK_FALSE(afterglow::newerLicenseCache(text));
    text.replace(text.find("Version: 1"), 10, "Version: 2");
    CHECK(afterglow::newerLicenseCache(text));
    CHECK_FALSE(afterglow::newerLicenseCache(""));
    CHECK_FALSE(afterglow::newerLicenseCache("Version: 2\n"));
}
