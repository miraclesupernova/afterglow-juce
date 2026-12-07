// The clock guard against a clock faked for the plugin alone (clock_guard.hpp): set back to the
// stored mark at every launch, or stopped. And what it must never do: lock out an honest
// computer that sleeps, has its clock corrected by time sync, keeps its licence folder on a
// file server, or runs two plugin formats at once.
//
// m.clock is the clock the plugin reads. m.file->system is the operating system's clock that
// stamps the licence file: the server's (the real time) when a tool fakes the plugin's clock,
// the plugin's own when nothing does.
#include "afterglow/license_cache.hpp"
#include "afterglow/licensing.hpp"
#include "machine.hpp"

#include <catch2/catch_test_macros.hpp>

using afterglow::decodeLicenseCache;
using afterglow::Outcome;
using S = afterglow::LicenseState;
using namespace afterglow::test;

namespace {
std::unique_ptr<Format> activated(World& w, Machine& m) {
    auto f = m.format();
    (*f)->load(w.ms);
    REQUIRE((*f)->activate("SERIAL-1", w.ms).kind == Outcome::Kind::Ok);
    REQUIRE(f->state() == S::Licensed);
    return f;
}

/// Sixty days of two-hour sessions, a day apart, each launched with the plugin's clock set to
/// the mark the licence file shows (no edit to the file).
void replayTheMark(World& w, Machine& m) {
    for (int day = 0; day < 60; ++day) {
        w.pass(kDay); // a real day passes; the plugin is closed
        const auto stored = decodeLicenseCache(*m.file->blob);
        REQUIRE(stored);
        m.clock.set(stored->highWater);
        auto session = m.format();
        (*session)->load(w.ms);
        w.run(*session, 2 * kHour, 10 * kMinute);
    }
}
} // namespace

TEST_CASE("clock guard: a clock set back to the stored mark each launch outlives no grace",
          "[clock-guard]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    m.file->system = &w.server; // the plugin's clock is faked; the system's is not
    activated(w, m);
    w.api.down = true; // a firewall rule for the plugin
    replayTheMark(w, m);
    auto last = m.format();
    (*last)->load(w.ms);
    CHECK(last->state() == S::Expired);  // the 14-day offline grace is long over
    CHECK_FALSE((*last)->clockBehind()); // and it says so: the licence ended
}

TEST_CASE("clock guard: a trial does not outlive its days on a clock set to the stored mark",
          "[clock-guard]") {
    World w;
    auto& m = w.machine();
    m.file->system = &w.server;
    auto f = m.format();
    (*f)->load(w.ms);
    REQUIRE((*f)->startTrial("", w.ms).kind == Outcome::Kind::Ok);
    w.api.down = true;
    replayTheMark(w, m);
    auto last = m.format();
    (*last)->load(w.ms);
    CHECK(last->state() == S::Expired); // 60 real days into a 14-day trial
}

TEST_CASE("clock guard: a stopped clock is caught while the plugin runs, and at the next launch",
          "[clock-guard]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = activated(w, m); // no stamps: only the monotonic clock tells
    w.api.down = true;
    const auto frozen = m.clock.nowUnixSeconds();
    for (int hour = 0; hour < 60 * 24; ++hour) {
        w.pass(kHour);
        m.clock.set(frozen);
        (*f)->tick(w.ms);
    }
    CHECK(f->state() == S::Expired); // 60 days of monotonic time, offline
    auto next = m.format();          // the next launch, on the same stopped clock
    (*next)->load(w.ms);
    CHECK(next->state() == S::Expired); // before any session could start on it
}

TEST_CASE("clock guard: a stopped clock trips within minutes, not hours", "[clock-guard]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = activated(w, m);
    w.api.down = true;
    const auto frozen = m.clock.nowUnixSeconds();
    for (int minute = 0; minute < 4; ++minute) {
        w.pass(kMinute);
        m.clock.set(frozen);
        (*f)->tick(w.ms);
    }
    CHECK(f->state() == S::Licensed); // within the skew
    for (int minute = 0; minute < 3; ++minute) {
        w.pass(kMinute);
        m.clock.set(frozen);
        (*f)->tick(w.ms);
    }
    CHECK(f->state() == S::Expired);
    CHECK((*f)->clockBehind()); // the clock, not the licence: set it right or connect
}

TEST_CASE("clock guard: a computer that sleeps keeps its licence", "[clock-guard]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    m.file->system = &m.clock; // nothing is faked
    auto f = activated(w, m);
    w.api.down = true;
    for (int night = 0; night < 10; ++night) {
        w.run(*f, 2 * kHour, kMinute);
        // Asleep for 10 hours: the wall clock moves on, the monotonic clock (as on macOS and
        // Linux) does not.
        w.server.advance(10 * kHour);
        m.clock.advance(10 * kHour);
        (*f)->tick(w.ms);
        REQUIRE(afterglow::allowsNewSession((*f)->snapshot()));
    }
    CHECK(f->state() == S::GracePeriod); // five days offline: the grace, not a rollback
    auto relaunched = m.format();
    (*relaunched)->load(w.ms);
    CHECK(afterglow::allowsNewSession((*relaunched)->snapshot()));
}

TEST_CASE("clock guard: time sync's small corrections are not a rollback", "[clock-guard]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    m.file->system = &m.clock;
    auto f = activated(w, m);
    w.api.down = true;
    // Slewed: the clock loses 0.05% (time sync's fastest correction) for ten days.
    for (int hour = 0; hour < 10 * 24; ++hour) {
        w.run(*f, kHour, 10 * kMinute);
        m.clock.advance(-2); // 1.8 seconds an hour
    }
    REQUIRE(f->state() == S::GracePeriod);
    // A clock that ran four minutes fast is stepped back.
    m.clock.advance(-4 * kMinute);
    w.run(*f, 2 * kHour, kMinute);
    CHECK(f->state() == S::GracePeriod);
    auto relaunched = m.format();
    (*relaunched)->load(w.ms);
    CHECK(afterglow::allowsNewSession((*relaunched)->snapshot()));
}

TEST_CASE("clock guard: a licence folder on a file server whose clock runs ahead",
          "[clock-guard]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    m.file->system = &m.clock;
    m.file->systemAhead = kHour; // the file server stamps an hour ahead of this computer
    activated(w, m);
    w.api.down = true;
    for (int day = 0; day < 5; ++day) {
        w.pass(kDay);
        auto session = m.format();
        (*session)->load(w.ms);
        w.run(*session, 2 * kHour, 10 * kMinute);
        REQUIRE(afterglow::allowsNewSession((*session)->snapshot()));
    }
}

TEST_CASE("clock guard: two formats in two processes share the file", "[clock-guard]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    m.file->system = &m.clock;
    auto vst3 = activated(w, m);
    // Each process has its own monotonic counter, on another origin.
    const std::int64_t auOrigin = 123'456'789;
    auto au = m.format();
    (*au)->load(w.ms + auOrigin);
    w.api.down = true;
    for (int minute = 0; minute < 3 * 24 * 60; ++minute) {
        w.pass(kMinute);
        (*vst3)->tick(w.ms);
        (*au)->tick(w.ms + auOrigin);
    }
    CHECK(vst3->state() == S::GracePeriod); // three days offline
    CHECK(au->state() == S::GracePeriod);
    auto relaunched = m.format();
    (*relaunched)->load(w.ms);
    CHECK(afterglow::allowsNewSession((*relaunched)->snapshot()));
}

TEST_CASE("clock guard: a computer whose clock runs days fast is not judged by its own stamps",
          "[clock-guard]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    m.file->system = &m.clock; // the whole computer runs three days fast, its stamps too
    m.clock.advance(3 * kDay);
    auto f = activated(w, m);
    w.run(*f, 2 * kHour, kMinute);
    CHECK(f->state() == S::Licensed);
    CHECK_FALSE((*f)->clockBehind());
    CHECK(w.api.calls("/validate") == 0); // its answer is a day good, on the server's clock
    w.api.down = true;
    auto relaunched = m.format(); // offline, only this computer's clock is known
    (*relaunched)->load(w.ms);
    w.run(*relaunched, 2 * kHour, kMinute);
    CHECK(afterglow::allowsNewSession((*relaunched)->snapshot()));
}

TEST_CASE("clock guard: online, the server's answers decide, without a call every minute",
          "[clock-guard]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    m.file->system = &w.server;
    activated(w, m);
    w.pass(kHour);
    m.clock.advance(-30 * kDay); // faked for the plugin, behind the file's stamp
    auto f = m.format();
    (*f)->load(w.ms);
    CHECK(f->state() == S::Expired); // offline it would be caught here
    w.run(*f, kDay, kMinute);
    CHECK(f->state() == S::Licensed); // the server measured the clock
    CHECK(w.api.calls("/validate") <= 3);
}
