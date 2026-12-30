// A trial, a sign-in or a sleep among several formats of one plugin on one computer, whose requests
// cross: what one writes between another's read and its own write must cost the customer nothing.
#include "crossing.hpp"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <optional>
#include <string>

using afterglow::Outcome;
using S = afterglow::LicenseState;
using namespace afterglow::test;

TEST_CASE("crossing: a trial started after the floating seat was removed", "[crossing]") {
    World w;
    auto& m = w.machine();
    w.api.addLicense("F", true);
    auto f = m.format();
    (*f)->load(w.ms);
    REQUIRE((*f)->activate("F", w.ms).kind == Outcome::Kind::Ok);
    w.api.removeSeat((*f)->licenseId(), deviceIdFor(kMachineA));
    w.run(*f, kHour);
    REQUIRE(f->state() == S::FloatingLeaseLost);
    const auto out = (*f)->startTrial("", w.ms);
    REQUIRE(out.kind == Outcome::Kind::Ok);
    CHECK(f->state() == S::Trial);
    w.run(*f, 3 * kDay, kHour);
    CHECK(f->state() == S::Trial);
    CHECK(m.format()->state() == S::Loading);
    auto g = m.format();
    (*g)->load(w.ms);
    CHECK(g->state() == S::Trial); // after a restart
}

TEST_CASE("crossing: another format removes the licence and starts a trial", "[crossing]") {
    const bool floating = GENERATE(false, true);
    CAPTURE(floating);
    Pair t(floating);
    REQUIRE((*t.b)->deactivate(t.w.ms).kind == Outcome::Kind::Ok);
    REQUIRE((*t.b)->startTrial("", t.w.ms).kind == Outcome::Kind::Ok);
    REQUIRE(t.b->state() == S::Trial);
    (*t.a)->tick(t.w.ms);
    REQUIRE((*t.a)->claims()->trial);
    CHECK(t.a->state() == S::Trial);
    t.w.run(*t.a, 2 * kDay, kHour);
    CHECK(t.a->state() == S::Trial);
}

TEST_CASE("crossing: a request that spans a sleep sets no clock", "[crossing]") {
    const std::int64_t slept = GENERATE(as<std::int64_t>{}, 600, 12 * kHour, 3 * kDay);
    CAPTURE(slept);
    World w;
    auto& m = w.machine();
    w.api.addLicense("S");
    SlowNet net(w);
    MemoryStorage st(m.file);
    FakeFingerprint fp(m.machineId);
    CountingEntropy en;
    afterglow::Licensing l(w.api.config(), {net, st, m.lock, m.clock, fp, en});
    l.load(w.ms);
    REQUIRE(l.activate("S", w.ms).kind == Outcome::Kind::Ok);
    net.delay = slept;
    REQUIRE(l.check(w.ms).kind == Outcome::Kind::Ok);
    CHECK(l.serverNow() == w.server.nowUnixSeconds());
    w.api.down = true; // the laptop leaves the network
    w.pass(kMinute);
    l.tick(w.ms);
    w.pass(kMinute);
    l.tick(w.ms);
    auto g = m.format();
    (*g)->load(w.ms);
    CHECK(g->state() == S::Licensed);
    CHECK_FALSE((*g)->clockBehind());
}

TEST_CASE("crossing: a floating licence made node-locked settles at the next launch",
          "[crossing]") {
    World w;
    auto& m = w.machine();
    w.api.addLicense("F", true);
    {
        auto f = m.format();
        (*f)->load(w.ms);
        REQUIRE((*f)->activate("F", w.ms).kind == Outcome::Kind::Ok);
    }
    w.pass(kHour);
    auto f = m.format();
    (*f)->load(w.ms);
    REQUIRE(f->state() == S::Loading);      // its lease ended
    w.api.tamper = [&](std::string& body) { // the signed LICENSE_NOT_FLOATING of the server
        if (body.find("\"code\":\"VALID\"") != std::string::npos) {
            const auto now = w.server.nowUnixSeconds();
            const auto until = now + 900;
            w.api.resign(body, "\"valid\":true,\"code\":\"VALID\"",
                         "\"valid\":false,\"code\":\"LICENSE_NOT_FLOATING\"");
            w.api.resign(body, ",\"lease_until\":" + std::to_string(until), "");
        }
    };
    const auto out = (*f)->tick(w.ms);
    CHECK(out.transition.next.state != S::Loading);
    w.run(*f, 3 * kHour);
    CHECK(f->state() != S::Loading);
}

TEST_CASE("crossing: another format's activation is seen while a sign-in waits", "[crossing]") {
    World w;
    auto& m = w.machine();
    w.api.addLicense("S");
    auto a = m.format(), b = m.format();
    (*a)->load(w.ms);
    (*b)->load(w.ms);
    (*a)->tick(w.ms);
    REQUIRE((*a)->beginAccountSignIn(w.ms).kind == Outcome::Kind::Waiting);
    REQUIRE((*b)->activate("S", w.ms).kind == Outcome::Kind::Ok);
    std::int64_t waited = 0;
    while (waited < 850 &&
           a->state() !=
               S::Licensed) { // as documented: when nextTickUnix() passes, at least every minute
        const auto due =
            std::clamp<std::int64_t>((*a)->nextTickUnix() - m.clock.nowUnixSeconds(), 1, 60);
        w.pass(due);
        waited += due;
        (*a)->tick(w.ms);
    }
    CAPTURE(waited);
    CHECK(waited <= 60);
}

TEST_CASE("crossing: a trial's format whose first check of the bought licence is lost",
          "[crossing]") {
    World w;
    auto& m = w.machine();
    w.api.addLicense("B");
    auto a = m.format(), b = m.format(), c = m.format();
    (*a)->load(w.ms);
    (*b)->load(w.ms);
    (*c)->load(w.ms);
    REQUIRE((*a)->startTrial("", w.ms).kind == Outcome::Kind::Ok);
    (*b)->tick(w.ms);
    (*c)->tick(w.ms);
    REQUIRE(b->state() == S::Trial);
    w.pass(10);
    REQUIRE((*a)->activate("B", w.ms).kind == Outcome::Kind::Ok);
    w.api.loseAnswer = true;
    (*b)->tick(w.ms); // adopts it; its check gets no answer
    REQUIRE((*b)->licenseId() == (*a)->licenseId());
    w.pass(60);
    (*c)->tick(w.ms); // another format's check is answered, and saved
    REQUIRE(c->state() == S::Licensed);
    w.run(*b, 20 * kHour);
    CHECK_FALSE((*b)->claims()->trial);
    CHECK(b->state() == S::Licensed);
}

TEST_CASE("crossing: a trial never replaces a bought licence it can't read", "[crossing]") {
    World w;
    auto& m = w.machine();
    w.api.addLicense("B");
    auto a = m.format(), b = m.format();
    (*b)->load(w.ms);
    (*a)->load(w.ms);
    REQUIRE((*a)->activate("B", w.ms).kind == Outcome::Kind::Ok);
    SECTION("a newer SDK's file") {
        auto& blob = *m.file->blob;
        blob.replace(blob.find("Version: 1"), 10, "Version: 2");
        b = m.format();
        (*b)->load(w.ms);
        (*b)->tick(w.ms);
    }
    SECTION("a read that fails for a moment") {
        m.file->failReads = true;
    }
    const std::string before = *m.file->blob;
    const auto out = (*b)->startTrial("", w.ms);
    m.file->failReads = false;
    CHECK(out.kind != Outcome::Kind::Ok);
    CHECK((*m.file->blob == before));
    (*a)->tick(w.ms);
    CHECK(a->state() == S::Licensed);
}

TEST_CASE("crossing: moving the licence file away gives a lost seat no more time", "[crossing]") {
    World w;
    auto& m = w.machine();
    w.api.addLicense("S", true);
    auto f = m.format();
    (*f)->load(w.ms);
    REQUIRE((*f)->activate("S", w.ms).kind == Outcome::Kind::Ok);
    auto session = afterglow::startSession((*f)->snapshot());
    const bool trick = GENERATE(false, true);
    CAPTURE(trick);
    w.api.down = true; // network blocked for good
    int minutes = 0;
    for (; minutes < 24 * 60 && session.audioAllowed; ++minutes) {
        w.pass(kMinute);
        std::optional<std::string> kept;
        if (trick && minutes % 10 == 0) {
            kept = m.file->blob;
            m.file->blob.reset();
        }
        (*f)->tick(w.ms);
        if (kept) {
            m.file->blob = kept;
            (*f)->tick(w.ms);
        }
        session = afterglow::refreshSession(session, (*f)->snapshot(), {w.ms, false});
    }
    CAPTURE(minutes);
    CHECK(minutes == 15 + 120); // the lease's own end, and the two hours after it
}

TEST_CASE("crossing: a trial another format started shows as one offline", "[crossing]") {
    Pair t;
    REQUIRE((*t.b)->deactivate(t.w.ms).kind == Outcome::Kind::Ok);
    REQUIRE((*t.b)->startTrial("", t.w.ms).kind == Outcome::Kind::Ok);
    t.w.api.down = true;
    t.w.run(*t.a, 13 * kDay, kHour);
    CHECK(t.a->state() == S::Trial);
}
