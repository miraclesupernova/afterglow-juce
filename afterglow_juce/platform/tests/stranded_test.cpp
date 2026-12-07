// A temporary file a failed Windows write kept (src/replace.cpp's adoptStranded), against a
// fake folder so that it runs on every system.
#include "afterglow/license_cache.hpp"
#include "replace.hpp"

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <optional>
#include <string>
#include <vector>

using afterglow::platform::detail::adoptStranded;
using afterglow::platform::detail::discardTemporaries;
using afterglow::platform::detail::StrandedSteps;

namespace {

/// A whole licence file's bytes, for licence id.
std::string whole(const std::string& id) {
    afterglow::LicenseCache cache;
    cache.licenseId = id;
    cache.credential = "cred";
    cache.token = "header.payload.signature";
    return *afterglow::encodeLicenseCache(cache);
}

/// The licence file and the temporary files beside it, newest first.
class FakeTemps final : public StrandedSteps {
  public:
    struct Temp {
        std::optional<std::string> contents; // nothing: a writer has it open
        bool there = true;
        bool held = false;       // a scanner holds it: unreadable for now, but not a writer's
        int removalsRefused = 0; // a scanner refuses this many deletions first
    };
    std::optional<std::string> licence; // the licence file's contents, when it is there
    std::vector<Temp> temps;
    bool moves = true;          // moving into the place succeeds
    bool folderInPlace = false; // a folder holds the place: no move succeeds, no licence reads

    /// Lists the ones there now, as a folder listing does; i below counts in that list.
    std::size_t temporaries() override {
        listed_.clear();
        for (std::size_t at = 0; at < temps.size(); ++at) {
            if (temps[at].there) {
                listed_.push_back(at);
            }
        }
        return listed_.size();
    }
    std::optional<std::string> readTemporary(std::size_t i) override {
        const Temp& t = temps[listed_[i]];
        return t.there && !t.held ? t.contents : std::nullopt;
    }
    bool licencePresent() override { return licence.has_value(); }
    bool moveIntoPlace(std::size_t i) override {
        Temp& t = temps[listed_[i]];
        if (!moves || folderInPlace || licence || !t.there || !t.contents || t.held) {
            return false;
        }
        licence = t.contents;
        t.there = false;
        return true;
    }
    void removeTemporary(std::size_t i) override {
        Temp& t = temps[listed_[i]];
        if (t.removalsRefused > 0) {
            --t.removalsRefused;
            return;
        }
        if (t.contents) { // a writer's open file is not deleted
            t.there = false;
        }
    }
    std::size_t left() const {
        std::size_t n = 0;
        for (const auto& t : temps) {
            n += t.there ? 1 : 0;
        }
        return n;
    }
    std::chrono::steady_clock::time_point now() override { return clock; }
    void pause() override { clock += std::chrono::milliseconds(1); }
    std::chrono::steady_clock::time_point clock{};

  private:
    std::vector<std::size_t> listed_;
};

} // namespace

TEST_CASE("stranded: a whole temporary file takes the empty place", "[stranded]") {
    FakeTemps f;
    f.temps = {{whole("lic_new")}, {whole("lic_old")}};
    REQUIRE(adoptStranded(f));
    CHECK(f.licence == whole("lic_new")); // the newest
    CHECK_FALSE(f.temps[1].there);        // the older one goes
}

TEST_CASE("stranded: a torn temporary file is deleted, never adopted", "[stranded]") {
    FakeTemps f;
    const std::string torn = whole("lic_new").substr(0, whole("lic_new").size() / 2);
    REQUIRE_FALSE(afterglow::decodeLicenseCache(torn));
    f.temps = {{torn}, {whole("lic_old")}};
    REQUIRE(adoptStranded(f));
    CHECK_FALSE(f.temps[0].there);
    CHECK(f.licence == whole("lic_old"));
}

TEST_CASE("stranded: a write under way is left alone", "[stranded]") {
    FakeTemps f;
    f.temps = {{std::nullopt}};
    CHECK_FALSE(adoptStranded(f));
    CHECK(f.temps[0].there);
    CHECK_FALSE(f.licence);
}

TEST_CASE("stranded: with the licence in place, kept files are only cleared", "[stranded]") {
    FakeTemps f;
    f.licence = whole("lic_current");
    f.temps = {{whole("lic_older")}, {std::nullopt}};
    CHECK_FALSE(adoptStranded(f));
    CHECK(f.licence == whole("lic_current"));
    CHECK_FALSE(f.temps[0].there);
    CHECK(f.temps[1].there); // a writer's
}

TEST_CASE("stranded: a file that cannot be moved yet is kept for the next try", "[stranded]") {
    FakeTemps f;
    f.moves = false;
    f.temps = {{whole("lic_new")}};
    CHECK_FALSE(adoptStranded(f));
    CHECK(f.temps[0].there);
    f.moves = true;
    REQUIRE(adoptStranded(f));
    CHECK(f.licence == whole("lic_new"));
}

TEST_CASE("stranded: removing the licence discards kept files", "[stranded]") {
    FakeTemps f;
    f.temps = {{whole("lic_new")}, {whole("lic_old")}};
    f.temps[0].removalsRefused = 20; // a scanner holds it for a moment
    CHECK(discardTemporaries(f));
    CHECK(f.left() == 0);
    CHECK_FALSE(adoptStranded(f)); // nothing left to bring a removed licence back
}

// One that outlasts the budget would come back at the next read: the removal says it failed.
TEST_CASE("stranded: a kept file that can't be discarded fails the removal", "[stranded]") {
    FakeTemps f;
    f.temps = {{whole("lic_new")}};
    f.temps[0].removalsRefused = 100'000;
    CHECK_FALSE(discardTemporaries(f));
    CHECK(f.temps[0].there);
}

// A newer kept file that can't be read now outranks an older one: adopting the older would
// put a stale licence in place.
TEST_CASE("stranded: an older file never wins over a newer one it can't read", "[stranded]") {
    FakeTemps f;
    f.temps = {{whole("lic_new"), true, true}, {whole("lic_old")}};
    CHECK_FALSE(adoptStranded(f));
    CHECK_FALSE(f.licence);
    CHECK(f.temps[1].there);
}

TEST_CASE("stranded: a file a scanner holds is kept, not taken for torn", "[stranded]") {
    FakeTemps f;
    f.temps = {{whole("lic_new"), true, true}};
    CHECK_FALSE(adoptStranded(f));
    CHECK(f.temps[0].there);
    f.temps[0].held = false;
    REQUIRE(adoptStranded(f));
    CHECK(f.licence == whole("lic_new"));
}

// A kept file is the licence while the place has none. A folder that took the place meanwhile
// is never replaced, so the kept file waits, and takes the place once the folder goes.
TEST_CASE("stranded: a kept file waits out a folder in the place, then is adopted", "[stranded]") {
    FakeTemps f;
    f.temps = {{whole("lic_new")}};
    f.folderInPlace = true;
    CHECK_FALSE(adoptStranded(f));
    CHECK(f.temps[0].there);
    f.folderInPlace = false;
    REQUIRE(adoptStranded(f));
    CHECK(f.licence == whole("lic_new"));
}
