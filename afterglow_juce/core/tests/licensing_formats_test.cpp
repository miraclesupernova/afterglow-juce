// Plugin formats sharing one machine's licence file: one activation serves them all, one
// check serves them all, and no format undoes another's activation or deactivation.
#include "afterglow/licensing.hpp"
#include "machine.hpp"

#include <catch2/catch_test_macros.hpp>

using afterglow::decodeLicenseCache;
using afterglow::Outcome;
using S = afterglow::LicenseState;
using namespace afterglow::test;

namespace {
struct TwoFormats {
    World w;
    Machine& m = w.machine();
    std::unique_ptr<Format> vst3 = m.format();
    std::unique_ptr<Format> au = m.format();

    TwoFormats() {
        w.api.addLicense("SERIAL-1");
        (*vst3)->load(w.ms);
        (*au)->load(w.ms);
    }
    void activateBoth() {
        REQUIRE((*vst3)->activate("SERIAL-1", w.ms).kind == Outcome::Kind::Ok);
        (*au)->tick(w.ms);
        REQUIRE(au->state() == S::Licensed);
    }
};
} // namespace

TEST_CASE("formats: an activation in one reaches a running other", "[formats]") {
    TwoFormats t;
    CHECK(t.au->state() == S::Unlicensed);
    REQUIRE((*t.vst3)->activate("SERIAL-1", t.w.ms).kind == Outcome::Kind::Ok);
    const Outcome out = (*t.au)->tick(t.w.ms);
    CHECK(t.au->state() == S::Licensed); // a fresh answer of its own confirmed the seat
    CHECK(out.transition.changed);
    CHECK(t.w.api.calls("/validate") == 1);
    CHECK((*t.au)->licenseId() == (*t.vst3)->licenseId());
}

TEST_CASE("formats: one daily check serves every format", "[formats]") {
    TwoFormats t;
    t.activateBoth();
    const int before = t.w.api.calls("/validate");
    t.w.pass(afterglow::kRefreshSeconds);
    (*t.vst3)->tick(t.w.ms);
    (*t.au)->tick(t.w.ms);
    CHECK(t.w.api.calls("/validate") == before + 1); // the AU took the VST3's answer
    CHECK(t.au->state() == S::Licensed);
}

TEST_CASE("formats: a denial one format saw reaches the other without a call", "[formats]") {
    TwoFormats t;
    t.activateBoth();
    t.w.api.license((*t.vst3)->licenseId()).code = "REVOKED";
    t.w.pass(afterglow::kRefreshSeconds);
    (*t.vst3)->tick(t.w.ms);
    CHECK(t.vst3->state() == S::Revoked);
    const int before = t.w.api.calls("/validate");
    (*t.au)->tick(t.w.ms);
    CHECK(t.au->state() == S::Revoked);
    CHECK(t.w.api.calls("/validate") == before);
}

TEST_CASE("formats: a grace period ends for both when one gets through", "[formats]") {
    TwoFormats t;
    t.activateBoth();
    t.w.api.down = true;
    t.w.pass(afterglow::kRefreshSeconds);
    (*t.vst3)->tick(t.w.ms);
    (*t.au)->tick(t.w.ms);
    REQUIRE(t.au->state() == S::GracePeriod);
    t.w.api.down = false;
    t.w.pass(afterglow::kValidateRetrySeconds);
    (*t.vst3)->tick(t.w.ms);
    CHECK(t.vst3->state() == S::Licensed);
    (*t.au)->tick(t.w.ms); // the file's token cannot lift it; its own fresh answer does
    CHECK(t.au->state() == S::Licensed);
}

TEST_CASE("formats: a re-activation in one is not undone by the other", "[formats]") {
    TwoFormats t;
    t.activateBoth();
    REQUIRE((*t.vst3)->activate("SERIAL-1", t.w.ms).kind == Outcome::Kind::Ok); // new credential
    const auto fresh = decodeLicenseCache(*t.m.file->blob)->credential;
    // The AU misses the change (its read fails) and validates with what it holds: its
    // answer must not put the old credential back.
    t.m.file->failReads = true;
    t.w.pass(afterglow::kRefreshSeconds);
    (*t.au)->tick(t.w.ms);
    t.m.file->failReads = false;
    CHECK(decodeLicenseCache(*t.m.file->blob)->credential == fresh);
    (*t.au)->tick(t.w.ms);
    CHECK(t.au->state() == S::Licensed);
}

TEST_CASE("formats: a deactivation in one reaches the other", "[formats]") {
    TwoFormats t;
    t.activateBoth();
    REQUIRE((*t.vst3)->deactivate(t.w.ms).kind == Outcome::Kind::Ok);
    const int before = static_cast<int>(t.w.api.requests().size());
    const Outcome out = (*t.au)->tick(t.w.ms);
    CHECK(t.au->state() == S::Unlicensed);
    CHECK_FALSE(out.transition.showNotice); // the customer did it
    CHECK(static_cast<int>(t.w.api.requests().size()) == before);
    t.w.pass(afterglow::kRefreshSeconds); // and it does not write the file back
    (*t.au)->tick(t.w.ms);
    CHECK_FALSE(t.m.file->blob);
}

TEST_CASE("formats: deactivating frees the seat the file holds now", "[formats]") {
    TwoFormats t;
    t.activateBoth();
    REQUIRE((*t.vst3)->activate("SERIAL-1", t.w.ms).kind == Outcome::Kind::Ok); // rotated
    // The AU has not ticked since: it deactivates with the file's credential, not its own.
    CHECK((*t.au)->deactivate(t.w.ms).kind == Outcome::Kind::Ok);
    CHECK_FALSE(t.m.file->blob);
    t.w.pass(afterglow::kRefreshSeconds);
    (*t.vst3)->tick(t.w.ms);
    CHECK(t.vst3->state() == S::Unlicensed);
}

TEST_CASE("formats: an unsaved seat gives way to another format's file", "[formats]") {
    TwoFormats t;
    t.m.lock.available = false;
    REQUIRE((*t.vst3)->activate("SERIAL-1", t.w.ms).code == afterglow::outcome::kNotSaved);
    t.m.lock.available = true;
    REQUIRE((*t.au)->activate("SERIAL-1", t.w.ms).kind == Outcome::Kind::Ok); // its file lands
    (*t.vst3)->tick(t.w.ms); // takes the AU's seat, and drops its own unsaved one
    CHECK((*t.vst3)->licenseId() == (*t.au)->licenseId());
    REQUIRE((*t.au)->deactivate(t.w.ms).kind == Outcome::Kind::Ok);
    (*t.vst3)->tick(t.w.ms);
    CHECK(t.vst3->state() == S::Unlicensed);
    CHECK_FALSE(t.m.file->blob); // not written back
}

// The customer activates another licence where one is already saved, and the write fails (a
// full disk, a folder gone read-only): the new seat is the one in use, and reaches the file
// when it can.
TEST_CASE("formats: a new seat that can't be saved isn't dropped for the older file", "[formats]") {
    TwoFormats t;
    t.w.api.addLicense("SERIAL-2");
    t.activateBoth();
    const std::string older = (*t.au)->licenseId();
    const std::string before = *t.m.file->blob;
    t.m.file->failWrites = true;
    const Outcome out = (*t.vst3)->activate("SERIAL-2", t.w.ms);
    REQUIRE(out.kind == Outcome::Kind::Ok);
    REQUIRE(out.code == afterglow::outcome::kNotSaved);
    const std::string newer = (*t.vst3)->licenseId();
    REQUIRE(newer != older);
    for (int i = 0; i < 3; ++i) { // the file still holds the older licence: ours stays
        t.w.pass(60);
        (*t.vst3)->tick(t.w.ms);
        CHECK((*t.vst3)->licenseId() == newer);
        CHECK(t.vst3->state() == S::Licensed);
        CHECK((*t.vst3)->unsaved());
    }
    CHECK(*t.m.file->blob == before);
    t.m.file->failWrites = false; // the disk has room again
    t.w.pass(60);
    (*t.vst3)->tick(t.w.ms);
    CHECK_FALSE((*t.vst3)->unsaved());
    CHECK(decodeLicenseCache(*t.m.file->blob)->licenseId == newer);
    (*t.au)->tick(t.w.ms); // and the other format follows it
    CHECK((*t.au)->licenseId() == newer);
}

TEST_CASE("formats: an unsaved seat still gives way to a file written after it", "[formats]") {
    TwoFormats t;
    t.w.api.addLicense("SERIAL-2");
    t.activateBoth();
    t.m.file->failWrites = true;
    REQUIRE((*t.vst3)->activate("SERIAL-2", t.w.ms).code == afterglow::outcome::kNotSaved);
    t.m.file->failWrites = false;
    // The other format activates again after it: a newer file than the unsaved seat.
    REQUIRE((*t.au)->activate("SERIAL-1", t.w.ms).kind == Outcome::Kind::Ok);
    (*t.vst3)->tick(t.w.ms);
    CHECK((*t.vst3)->licenseId() == (*t.au)->licenseId());
    CHECK_FALSE((*t.vst3)->unsaved());
    CHECK(decodeLicenseCache(*t.m.file->blob)->licenseId == (*t.au)->licenseId());
}

TEST_CASE("formats: an unsaved seat whose file couldn't be read then is kept", "[formats]") {
    TwoFormats t;
    t.w.api.addLicense("SERIAL-2");
    t.activateBoth();
    t.m.file->failWrites = true;
    t.m.file->failReads = true; // the folder is gone altogether
    REQUIRE((*t.vst3)->activate("SERIAL-2", t.w.ms).code == afterglow::outcome::kNotSaved);
    const std::string newer = (*t.vst3)->licenseId();
    (*t.vst3)->tick(t.w.ms);
    CHECK((*t.vst3)->licenseId() == newer);
    t.m.file->failWrites = false;
    t.m.file->failReads = false;
    (*t.vst3)->tick(t.w.ms);
    CHECK((*t.vst3)->licenseId() == newer);
    CHECK(decodeLicenseCache(*t.m.file->blob)->licenseId == newer);
}

// A trial, or a floating licence with no seat free, open in one format while the customer
// activates the licence they bought in another: the first one follows, without a reload.
TEST_CASE("formats: a licence activated in another format replaces a trial or a lost seat",
          "[formats]") {
    World w;
    auto& m = w.machine();
    w.api.trialSeconds = 7 * kDay;
    w.api.addLicense("FLOAT-1", true);
    w.api.addLicense("BOUGHT-1");
    auto f = m.format();
    (*f)->load(w.ms);
    SECTION("a trial") {
        REQUIRE((*f)->startTrial("me@example.com", w.ms).kind == Outcome::Kind::Ok);
        REQUIRE(f->state() == S::Trial);
    }
    SECTION("a seat") {
        REQUIRE((*f)->activate("FLOAT-1", w.ms).kind == Outcome::Kind::Ok);
        REQUIRE(f->state() == S::FloatingLeased);
    }
    SECTION("no seat") {
        REQUIRE((*f)->activate("FLOAT-1", w.ms).kind == Outcome::Kind::Ok);
        REQUIRE((*f)->release(w.ms).kind == Outcome::Kind::Ok);
        REQUIRE(f->state() == S::FloatingLeaseLost);
    }
    auto g = m.format();
    (*g)->load(w.ms);
    REQUIRE((*g)->activate("BOUGHT-1", w.ms).kind == Outcome::Kind::Ok);
    (*f)->tick(w.ms);
    CHECK((*f)->licenseId() == (*g)->licenseId());
    CHECK(f->state() == S::Licensed);
}
