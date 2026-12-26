// A computer whose clock runs steadily slow is honest: the difference the server's answer measured
// is kept in the licence file, so an offline launch doesn't mistake it for a clock set back.
#include "machine.hpp"

#include <catch2/catch_test_macros.hpp>

using afterglow::LicenseState;
using afterglow::Outcome;
using afterglow::test::kDay;
using afterglow::test::kHour;
using afterglow::test::kMinute;
using afterglow::test::World;

namespace {
/// A computer slow by this much, activated online, a minute ago.
struct Slow {
    explicit Slow(std::int64_t by) : m(w.machine()) {
        m.clock.advance(-by);
        w.api.addLicense("S");
        auto f = m.format();
        (*f)->load(w.ms);
        REQUIRE((*f)->activate("S", w.ms).kind == Outcome::Kind::Ok);
        w.api.down = true;
        w.pass(kMinute);
    }
    LicenseState relaunched() {
        auto g = m.format();
        (*g)->load(w.ms);
        (*g)->tick(w.ms);
        return g->state();
    }
    World w;
    afterglow::test::Machine& m;
};
} // namespace

TEST_CASE("a slow clock plays at an offline launch", "[licensing][clock]") {
    CHECK(Slow(10 * kMinute).relaunched() == LicenseState::Licensed);
    CHECK(Slow(5 * kHour).relaunched() == LicenseState::Licensed);
    CHECK(Slow(kDay).relaunched() == LicenseState::Licensed);
}

TEST_CASE("a clock more than a day slow is not saved", "[licensing][clock]") {
    Slow s(kDay + kHour);
    CHECK(s.m.file->blob->find("Clock-Behind") == std::string::npos);
    CHECK(s.relaunched() == LicenseState::Expired);
    s.w.api.down = false; // and online, it plays
    auto g = s.m.format();
    (*g)->load(s.w.ms);
    (*g)->tick(s.w.ms);
    s.w.pass(kMinute);
    (*g)->tick(s.w.ms);
    CHECK(g->state() == LicenseState::Licensed);
}

TEST_CASE("a difference in the file over a day is not believed", "[licensing][clock]") {
    Slow s(10 * kMinute);
    auto& blob = *s.m.file->blob;
    const auto at = blob.find("Clock-Behind: 600");
    REQUIRE(at != std::string::npos);
    blob.replace(at, 17, "Clock-Behind: 172800");
    CHECK(s.relaunched() == LicenseState::Expired);
}

TEST_CASE("the saved difference never hides a clock set back further", "[licensing][clock]") {
    Slow s(10 * kMinute);
    s.m.clock.advance(-3 * kDay);
    CHECK(s.relaunched() == LicenseState::Expired);
}

TEST_CASE("a slow clock put right plays on, and is forgotten", "[licensing][clock]") {
    Slow s(5 * kHour);
    s.m.clock.advance(5 * kHour);
    CHECK(s.relaunched() == LicenseState::Licensed);
    s.w.api.down = false;
    s.w.pass(2 * kDay);
    CHECK(s.relaunched() == LicenseState::Licensed);
    CHECK(s.m.file->blob->find("Clock-Behind") == std::string::npos);
}

TEST_CASE("a slow clock put right loses nothing of its time offline", "[licensing][clock]") {
    Slow s(5 * kHour);
    s.m.clock.advance(5 * kHour);
    auto g = s.m.format();
    (*g)->load(s.w.ms);
    REQUIRE((*g)->claims());
    s.w.pass((*g)->claims()->exp - s.m.clock.nowUnixSeconds() - 2 * kHour);
    const auto state = s.relaunched(); // two hours to go: the saved five aren't added
    CHECK((state == LicenseState::Licensed || state == LicenseState::GracePeriod));
}

TEST_CASE("the saved difference doesn't lengthen a licence offline", "[licensing][clock]") {
    Slow s(5 * kHour);
    auto g = s.m.format();
    (*g)->load(s.w.ms);
    s.w.run(*g, 60 * kDay, kHour); // past any token's end
    CHECK(g->state() == LicenseState::Expired);
    CHECK(s.relaunched() == LicenseState::Expired);
}
