// Migrating the licence file an earlier version left on the computer: the seller's
// server says whether it is theirs, and a yes is an activation like any other.
#include "afterglow/licensing.hpp"
#include "machine.hpp"

#include <catch2/catch_test_macros.hpp>

using afterglow::decodeLicenseCache;
using afterglow::kMaxLegacyLicenseBytes;
using afterglow::Outcome;
using S = afterglow::LicenseState;
using namespace afterglow::test;

namespace {
const std::string kStudioFile("\xef\xbb\xbf"
                              "OLD LICENCE\r\nmachine=studio\r\n");
const std::string kLaptopFile("\xef\xbb\xbf"
                              "OLD LICENCE\r\nmachine=laptop\r\n");
} // namespace

TEST_CASE("migration: an earlier version's file activates, and every format sees it",
          "[licensing][migration]") {
    World w;
    w.api.addLicense("OLD-0001").maxActivations = 2;
    w.api.legacyFiles[kStudioFile] = "OLD-0001";
    w.api.legacyFiles[kLaptopFile] = "OLD-0001";
    auto& studio = w.machine();
    auto f = studio.format();
    (*f)->load(w.ms);
    const Outcome out = (*f)->migrate(kStudioFile, w.ms);
    REQUIRE(out.kind == Outcome::Kind::Ok);
    CHECK(f->state() == S::Licensed);
    CHECK(w.api.lastLegacyFile == kStudioFile); // byte for byte: the BOM and CRLF too
    const auto file = decodeLicenseCache(*studio.file->blob);
    REQUIRE(file);
    CHECK(file->licenseId == (*f)->licenseId());
    CHECK(file->credential.rfind("agdc_", 0) == 0);

    auto other = studio.format(); // another format on the same computer
    CHECK((*other)->load(w.ms).kind == Outcome::Kind::Ok);
    CHECK(other->state() == S::Licensed);

    // A second computer, another file of the same purchase: a seat on the same licence.
    auto laptop = w.machine().format();
    (*laptop)->load(w.ms);
    REQUIRE((*laptop)->migrate(kLaptopFile, w.ms).kind == Outcome::Kind::Ok);
    CHECK((*laptop)->licenseId() == (*f)->licenseId());
}

TEST_CASE("migration: a file not theirs, or no answer, leaves the computer as it was",
          "[licensing][migration]") {
    World w;
    auto& m = w.machine();
    auto f = m.format();
    (*f)->load(w.ms);
    Outcome out = (*f)->migrate("someone else's file", w.ms);
    CHECK(out.kind == Outcome::Kind::Denied);
    CHECK(out.code == "NOT_FOUND");
    CHECK(f->state() == S::Unlicensed);
    CHECK_FALSE(m.file->blob);
    w.api.down = true;
    out = (*f)->migrate(kStudioFile, w.ms);
    CHECK(out.kind == Outcome::Kind::Unreachable);
    CHECK(f->state() == S::Unlicensed);
}

TEST_CASE("migration: an empty file or one over the cap is never sent", "[licensing][migration]") {
    World w;
    auto f = w.machine().format();
    (*f)->load(w.ms);
    for (const std::string& file : {std::string(), std::string(kMaxLegacyLicenseBytes + 1, 'x')}) {
        const Outcome out = (*f)->migrate(file, w.ms);
        CHECK(out.kind == Outcome::Kind::Failed);
        CHECK(out.code == afterglow::outcome::kLegacySize);
    }
    CHECK(w.api.calls("/migrations") == 0);
    w.api.legacyFiles[std::string(kMaxLegacyLicenseBytes, 'x')] = "NONE";
    CHECK((*f)->migrate(std::string(kMaxLegacyLicenseBytes, 'x'), w.ms).kind !=
          Outcome::Kind::Failed); // at the cap: sent
    CHECK(w.api.calls("/migrations") == 1);
}
