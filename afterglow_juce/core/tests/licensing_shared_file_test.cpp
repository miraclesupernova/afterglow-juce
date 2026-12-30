// Several formats writing one licence file, each between its own read and write: the server's
// latest word, a borrow, the latest offline request and the licence itself all survive.
#include "machine.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <utility>

using afterglow::decodeLicenseCache;
using afterglow::LicenseCache;
using afterglow::Outcome;
using S = afterglow::LicenseState;
using namespace afterglow::test;

namespace {
struct Pair {
    World w;
    Machine& m = w.machine();
    std::unique_ptr<Format> a = m.format();
    std::unique_ptr<Format> b = m.format();

    explicit Pair(bool floating = false) {
        w.api.addLicense("S", floating);
        (*a)->load(w.ms);
        (*b)->load(w.ms);
        REQUIRE((*a)->activate("S", w.ms).kind == Outcome::Kind::Ok);
        (*b)->tick(w.ms);
        REQUIRE((*b)->licenseId() == (*a)->licenseId());
    }
    LicenseCache file() const { return *decodeLicenseCache(*m.file->blob); }
    /// What the server said in the file's token, whatever its age.
    std::string fileSays() const {
        const auto c =
            afterglow::verifyToken(file().token, w.api.config().keys, m.clock.nowUnixSeconds());
        const auto aged = afterglow::verifyToken(file().token, w.api.config().keys,
                                                 m.clock.nowUnixSeconds() - 90 * kMinute);
        return c ? c->code : aged ? aged->code : "";
    }
    /// Runs f once, as another process would, when the next answer is on its way.
    void whileAnswering(std::function<void()> f) {
        w.api.tamper = [f = std::move(f), done = false](std::string&) mutable {
            if (!std::exchange(done, true)) {
                f();
            }
        };
    }
    /// Runs f once, as another process would, between the next tick's reading of the file and
    /// its taking the lock to save: the second read is the one under the lock.
    void beforeSaving(std::function<void()> f) {
        m.file->beforeRead = [this, f = std::move(f), reads = 0]() mutable {
            if (++reads == 2) {
                m.lock.held = false;
                f();
                m.lock.held = true;
            }
        };
    }
    std::unique_ptr<Format> relaunch() {
        auto f = m.format();
        (*f)->load(w.ms);
        (*f)->tick(w.ms);
        return f;
    }
};
} // namespace

TEST_CASE("shared file: a borrow outlives another format's renewal in flight", "[formats]") {
    Pair t(true);
    const std::int64_t apart = GENERATE(0, 1); // seconds between the two answers
    t.whileAnswering([&] {
        t.w.pass(apart);
        REQUIRE((*t.a)->borrow(7 * kDay, t.w.ms).kind == Outcome::Kind::Ok);
    });
    (*t.b)->check(t.w.ms);
    CHECK(t.file().borrowedUntil > t.w.server.nowUnixSeconds() + 6 * kDay);

    t.w.api.down = true;
    t.w.run(*t.b, 10 * kMinute);
    if (GENERATE(true, false)) { // or the format that borrowed is closed: the file is all there is
        t.w.run(*t.a, 2 * kDay, kHour);
    } else {
        t.w.pass(2 * kDay);
    }
    CHECK(t.relaunch()->state() == S::FloatingLeased);
}

TEST_CASE("shared file: a seat given back stays so, whatever was in flight", "[formats]") {
    Pair t(true);
    t.whileAnswering([&] { REQUIRE((*t.a)->release(t.w.ms).kind == Outcome::Kind::Ok); });
    (*t.b)->check(t.w.ms);
    CHECK(t.file().released);
    (*t.b)->tick(t.w.ms);
    CHECK((*t.b)->seatGivenBack());
    // And taken again on purpose, it is taken for both.
    REQUIRE((*t.b)->lease(t.w.ms).kind == Outcome::Kind::Ok);
    CHECK_FALSE(t.file().released);
    (*t.a)->tick(t.w.ms);
    CHECK_FALSE((*t.a)->seatGivenBack());
}

TEST_CASE("shared file: an older valid answer never replaces a denial", "[formats]") {
    Pair t;
    t.w.pass(61 * kMinute); // b's hourly save of its clock mark is due
    t.w.api.license((*t.a)->licenseId()).code = "REVOKED";
    SECTION("written between b's read and its save") {
        t.beforeSaving([&] { (*t.a)->check(t.w.ms); });
        (*t.b)->tick(t.w.ms);
        t.m.file->beforeRead = nullptr;
        CHECK(t.fileSays() == "REVOKED");
        t.w.api.down = true;
        (*t.b)->tick(t.w.ms);
    }
    SECTION("read two hours later: the denial's token has run out, its word hasn't") {
        (*t.a)->check(t.w.ms);
        t.w.api.down = true;
        t.w.pass(2 * kHour); // the computer slept
        (*t.b)->tick(t.w.ms);
        CHECK(t.fileSays() == "REVOKED");
    }
    CHECK(t.a->state() == S::Revoked);
    CHECK(t.b->state() == S::Revoked);
    CHECK(t.relaunch()->state() == S::Revoked);
}

TEST_CASE("shared file: a later answer brings its own clock mark", "[formats]") {
    Pair t;
    const std::int64_t fast = GENERATE(10, 30) * kDay; // within the token's 14 days, and past
    t.m.clock.advance(fast); // fast for a moment: both formats, and the file, have seen it
    t.w.api.down = true;
    (*t.a)->tick(t.w.ms);
    (*t.b)->tick(t.w.ms);
    t.m.clock.advance(-fast);
    t.w.api.down = false;
    t.w.pass(kMinute);
    (*t.a)->tick(t.w.ms);
    REQUIRE(t.a->state() == S::Licensed); // the server's time forgave it
    CHECK(t.file().highWater <= t.m.clock.nowUnixSeconds());
    t.w.api.down = true;
    (*t.b)->tick(t.w.ms);
    CHECK_FALSE((*t.b)->clockBehind());
    CHECK(t.file().highWater <= t.m.clock.nowUnixSeconds());
    CHECK(t.relaunch()->state() == S::Licensed);
}

TEST_CASE("shared file: another format's saves keep the latest offline request", "[formats]") {
    Pair t;
    t.w.api.down = true;
    REQUIRE((*t.a)->offlineRequest(t.w.ms).outcome.kind == Outcome::Kind::Ok);
    t.w.pass(kMinute);
    (*t.a)->tick(t.w.ms);
    const std::string later = (*t.b)->offlineRequest(t.w.ms).text;
    const auto nonce = t.file().offlineRequest;
    t.w.run(*t.a, 3 * kHour); // saves its clock mark hourly
    CHECK(t.file().offlineRequest == nonce);
    const auto answer = t.w.api.offlineLicenseFile("S", later, 300 * kDay);
    auto c = t.m.format();
    (*c)->load(t.w.ms);
    CHECK((*c)->importLicenseFile(answer, t.w.ms).kind == Outcome::Kind::Ok);
    // Answered: a's old request doesn't come back with its next save.
    t.w.run(*t.a, 3 * kHour);
    CHECK(t.file().offlineRequest.empty());
}

TEST_CASE("shared file: a request made as another format saves is kept", "[formats]") {
    Pair t;
    t.w.api.down = true;
    REQUIRE((*t.a)->offlineRequest(t.w.ms).outcome.kind == Outcome::Kind::Ok);
    t.w.pass(61 * kMinute); // a's hourly save is due
    std::string later;
    t.beforeSaving([&] { later = (*t.b)->offlineRequest(t.w.ms).text; });
    (*t.a)->tick(t.w.ms);
    t.m.file->beforeRead = nullptr;
    REQUIRE_FALSE(later.empty());
    CHECK(later.find(t.file().offlineRequest) != std::string::npos);
}

TEST_CASE("shared file: a request the file never got is not lost to an older one", "[formats]") {
    Pair t;
    t.w.api.down = true;
    REQUIRE((*t.b)->offlineRequest(t.w.ms).outcome.kind == Outcome::Kind::Ok);
    t.m.file->failWrites = true;
    const auto made = (*t.a)->offlineRequest(t.w.ms);
    REQUIRE(made.outcome.code == afterglow::outcome::kNotSaved);
    t.m.file->failWrites = false;
    t.w.run(*t.a, 2 * kHour);
    const auto parsed = afterglow::decodeLicenseCache(*t.m.file->blob);
    CHECK(made.text.find(parsed->offlineRequest) != std::string::npos);
}

TEST_CASE("shared file: a spoilt file is mended by a licence in hand", "[formats]") {
    Pair t;
    t.w.api.down = true;
    t.m.file->blob = std::string(200, '\0');
    SECTION("at the next tick") {
        (*t.a)->tick(t.w.ms);
    }
    SECTION("or with an offline request") {
        REQUIRE((*t.a)->offlineRequest(t.w.ms).outcome.code.empty());
    }
    SECTION("and a launch meanwhile takes it up, offline too") {
        auto late = t.m.format();
        REQUIRE((*late)->load(t.w.ms).code == afterglow::outcome::kUnreadable);
        CHECK_FALSE((*late)->tick(t.w.ms).transition.changed); // said once
        (*t.a)->tick(t.w.ms);
        (*late)->tick(t.w.ms);
        CHECK(late->state() == S::Licensed);
    }
    REQUIRE(decodeLicenseCache(*t.m.file->blob));
    CHECK(t.file().licenseId == (*t.a)->licenseId());
    CHECK(t.relaunch()->state() == S::Licensed);
}

TEST_CASE("shared file: a newer version's file is not mended", "[formats]") {
    Pair t;
    auto& blob = *t.m.file->blob;
    blob.replace(blob.find("Version: 1"), 10, "Version: 2");
    const std::string newer = blob;
    t.w.run(*t.a, kDay, kHour);
    CHECK(*t.m.file->blob == newer);
    CHECK(t.a->state() == S::Licensed);
}

TEST_CASE("shared file: a file away for a moment ends nothing for good", "[formats]") {
    const bool floating = GENERATE(false, true);
    Pair t(floating);
    t.w.api.down = true;
    const auto kept = t.m.file->blob;
    t.m.file->blob.reset();
    t.w.pass(kMinute);
    (*t.a)->tick(t.w.ms);
    CHECK(t.a->state() == S::Unlicensed); // as after a deactivation in another format
    t.m.file->blob = kept;
    t.w.pass(kMinute);
    CHECK((*t.a)->tick(t.w.ms).transition.changed);
    CHECK(t.a->state() == (floating ? S::FloatingLeased : S::Licensed));
}

TEST_CASE("shared file: a deactivation, then a request, still ends the others", "[formats]") {
    Pair t;
    REQUIRE((*t.a)->deactivate(t.w.ms).kind == Outcome::Kind::Ok);
    REQUIRE((*t.a)->offlineRequest(t.w.ms).outcome.kind == Outcome::Kind::Ok);
    (*t.b)->tick(t.w.ms);
    CHECK(t.b->state() == S::Unlicensed);
    CHECK((*t.b)->licenseId().empty());
}
