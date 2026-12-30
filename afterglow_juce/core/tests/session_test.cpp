// Session latch tests: the audio rules (never mute mid-playback; a lost lease's cap), as
// invariants over every state and event, plus the timed cases (pending cap, lost-lease cap).
#include "afterglow/license_state.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cstdint>

using afterglow::apply;
using afterglow::Event;
using afterglow::EventKind;
using afterglow::kLostLeaseCapMs;
using afterglow::kMaxPendingMs;
using afterglow::LicenseState;
using afterglow::refreshSession;
using afterglow::Session;
using afterglow::sessionAudioEnabled;
using afterglow::SessionInput;
using afterglow::Snapshot;
using afterglow::startSession;

namespace {

using S = LicenseState;
using E = EventKind;

constexpr S kStates[] = {S::Loading,  S::Unlicensed,     S::Trial,
                         S::Licensed, S::GracePeriod,    S::Expired,
                         S::Revoked,  S::FloatingLeased, S::FloatingLeaseLost};

constexpr E kEvents[] = {
    E::CacheEmpty,       E::TrialStarted,  E::Activated,        E::Validated,
    E::ValidationFailed, E::RefreshDue,    E::GraceExpired,     E::Expired,
    E::Revoked,          E::LeaseAcquired, E::LeaseRenewFailed, E::Deactivated,
    E::LoadFailed,       E::NotActivated,  E::NotFound,         E::ClockRolledBack};

constexpr std::int64_t kStart = 1'000;
constexpr std::int64_t kLater = kStart + 10 * kLostLeaseCapMs;

SessionInput at(std::int64_t nowMs, bool playing) {
    return SessionInput{nowMs, playing};
}

/// Runs every event (both flags) from every state and calls check(sessionBefore, after).
template <typename Check> void forEveryTransition(Check check) {
    for (const S from : kStates) {
        for (const E e : kEvents) {
            for (const bool floating : {false, true}) {
                for (const bool fresh : {false, true}) {
                    CAPTURE(afterglow::toString(from), static_cast<int>(e), floating, fresh);
                    const Snapshot before{from};
                    const Session session = startSession(before);
                    const Snapshot after = apply(before, Event{e, floating, fresh, kStart}).next;
                    check(session, after);
                }
            }
        }
    }
}

} // namespace

// While the transport plays, nothing mutes a resolved session, however long it runs.
TEST_CASE("no event mutes a playing session", "[session][invariant]") {
    forEveryTransition([](const Session& session, const Snapshot& after) {
        if (!session.resolved || !sessionAudioEnabled(session)) {
            return;
        }
        CHECK(sessionAudioEnabled(refreshSession(session, after, at(kLater, true))));
    });
}

// At rest, only a session whose lease was lost more than the cap ago is muted; every other
// denial applies to new sessions only.
TEST_CASE("at rest, only a lost lease past the cap mutes", "[session][invariant]") {
    forEveryTransition([](const Session& session, const Snapshot& after) {
        if (!session.resolved || !sessionAudioEnabled(session)) {
            return;
        }
        const Session seen = refreshSession(session, after, at(kStart, false));
        CHECK(sessionAudioEnabled(seen)); // the loss was just seen: under the cap
        const bool leaseGone = session.onLease && !afterglow::allowsNewSession(after);
        CHECK(sessionAudioEnabled(refreshSession(seen, after, at(kLater, false))) == !leaseGone);
    });
}

TEST_CASE("a lost lease plays up to the cap, then mutes only when stopped", "[session]") {
    const Snapshot leased{S::FloatingLeased};
    auto session = startSession(leased);
    REQUIRE(session.onLease);
    const std::int64_t lostAt = kStart + 60'000;
    const Snapshot lost = apply(leased, Event{E::LeaseRenewFailed, true, true, lostAt}).next;

    session = refreshSession(session, lost, at(lostAt + kLostLeaseCapMs - 1, false));
    CHECK(sessionAudioEnabled(session)); // under the cap, even at rest
    session = refreshSession(session, lost, at(lostAt + kLostLeaseCapMs, true));
    CHECK(sessionAudioEnabled(session)); // over the cap but playing: never mid-playback
    session = refreshSession(session, lost, at(lostAt + kLostLeaseCapMs, false));
    CHECK_FALSE(sessionAudioEnabled(session)); // over the cap and stopped
    session = refreshSession(session, lost, at(lostAt + kLostLeaseCapMs + 1, true));
    CHECK_FALSE(sessionAudioEnabled(session)); // pressing play does not bring it back

    const Snapshot again = apply(lost, Event{E::LeaseAcquired, true, true, lostAt + 1}).next;
    session = refreshSession(session, again, at(lostAt + kLostLeaseCapMs + 2, true));
    CHECK(sessionAudioEnabled(session)); // a new lease does
    const std::int64_t lostAgain = lostAt + kLostLeaseCapMs + 3;
    const Snapshot lostTwice = apply(again, Event{E::LeaseRenewFailed, true, true, lostAgain}).next;
    session = refreshSession(session, lostTwice, at(lostAgain + 1, false));
    CHECK(sessionAudioEnabled(session)); // and the next loss starts a new cap
}

// A lease can also end by revocation or expiry; the cap starts when the session sees it.
// A host that stops processing sees neither the lease's return nor its second loss.
TEST_CASE("a lease lost again while no block ran counts from the last loss", "[session]") {
    Snapshot snap{S::FloatingLeased};
    auto session = startSession(snap);
    snap.state = S::FloatingLeaseLost;
    snap.leaseLostAtMs = kStart;
    session = refreshSession(session, snap, at(kStart, true));
    snap.leaseLostAtMs = kStart + 2 * kLostLeaseCapMs;
    session = refreshSession(session, snap, at(snap.leaseLostAtMs + 1, false));
    CHECK(sessionAudioEnabled(session));
    session = refreshSession(session, snap, at(snap.leaseLostAtMs + kLostLeaseCapMs, false));
    CHECK_FALSE(sessionAudioEnabled(session));
}

TEST_CASE("the cap applies however the lease was lost", "[session]") {
    auto session = startSession(Snapshot{S::FloatingLeased});
    session = refreshSession(session, Snapshot{S::Revoked}, at(kStart + 5, true));
    session =
        refreshSession(session, Snapshot{S::Revoked}, at(kStart + 4 + kLostLeaseCapMs, false));
    CHECK(sessionAudioEnabled(session));
    session =
        refreshSession(session, Snapshot{S::Revoked}, at(kStart + 5 + kLostLeaseCapMs, false));
    CHECK_FALSE(sessionAudioEnabled(session));
}

// The customer replaced the floating licence with one of their own while the session ran.
TEST_CASE("a session that left its lease for a licence is not capped", "[session]") {
    for (const S now : {S::Licensed, S::Trial, S::GracePeriod}) {
        auto session = startSession(Snapshot{S::FloatingLeased});
        session = refreshSession(session, Snapshot{S::FloatingLeaseLost, kStart}, at(kStart, true));
        session = refreshSession(session, Snapshot{now}, at(kStart + 1, true));
        CHECK_FALSE(session.onLease);
        session = refreshSession(session, Snapshot{S::Expired}, at(kStart + 2, false));
        session = refreshSession(session, Snapshot{S::Expired}, at(kLater, false));
        CHECK(sessionAudioEnabled(session));
    }
}

TEST_CASE("node-locked sessions are never capped", "[session]") {
    auto session = startSession(Snapshot{S::Licensed});
    CHECK_FALSE(session.onLease);
    session = refreshSession(session, Snapshot{S::Revoked}, at(kLater, false));
    CHECK(sessionAudioEnabled(session));
}

TEST_CASE("a pending session passes audio, then the first resolved state decides once",
          "[session]") {
    const auto pending = startSession(Snapshot{S::Loading});
    CHECK_FALSE(pending.resolved);
    CHECK(sessionAudioEnabled(pending)); // a licensed user's first blocks are not silent
    CHECK_FALSE(refreshSession(pending, Snapshot{S::Loading}, at(kStart + 1, true)).resolved);

    // An unlicensed user is not latched on by the loading grace...
    const auto unlicensed = refreshSession(pending, Snapshot{S::Unlicensed}, at(kStart, true));
    CHECK(unlicensed.resolved);
    CHECK_FALSE(sessionAudioEnabled(unlicensed));
    // ...and a licensed one stays on for good.
    auto licensed = refreshSession(pending, Snapshot{S::Licensed}, at(kStart, true));
    licensed = refreshSession(licensed, Snapshot{S::Revoked}, at(kLater, false));
    CHECK(sessionAudioEnabled(licensed));
}

// The review's finding: a load that never finishes must not be a free licence.
TEST_CASE("a pending session resolves off after the pending cap", "[session]") {
    // Constructed long before its first block, as when a host loads a project: the timer
    // runs from the first block, so a licensed user's first blocks still play.
    auto pending = startSession(Snapshot{S::Loading});
    const Snapshot loading{S::Loading};
    const std::int64_t firstBlock = kStart + 60'000;
    pending = refreshSession(pending, loading, at(firstBlock, true));
    CHECK_FALSE(pending.resolved);
    CHECK(sessionAudioEnabled(pending));
    CHECK(sessionAudioEnabled(
        refreshSession(pending, loading, at(firstBlock + kMaxPendingMs - 1, true))));
    const auto timedOut = refreshSession(pending, loading, at(firstBlock + kMaxPendingMs, true));
    CHECK(timedOut.resolved);
    CHECK_FALSE(sessionAudioEnabled(timedOut));
    // A licence that arrives later still turns it on.
    CHECK(sessionAudioEnabled(refreshSession(timedOut, Snapshot{S::Licensed}, at(kLater, true))));
}

TEST_CASE("denials apply to new sessions; activation reaches running ones", "[session]") {
    auto snap = apply(Snapshot{S::Unlicensed}, Event{E::Activated, true, true, kStart}).next;
    const auto running = startSession(snap);
    snap = apply(snap, Event{E::LeaseRenewFailed, true, true, kStart}).next;
    CHECK(sessionAudioEnabled(refreshSession(running, snap, at(kStart + 1, false))));
    CHECK_FALSE(sessionAudioEnabled(startSession(snap))); // a new instance waits

    const auto waiting = startSession(Snapshot{S::Unlicensed});
    CHECK_FALSE(sessionAudioEnabled(waiting));
    const auto activated =
        apply(Snapshot{S::Unlicensed}, Event{E::Activated, false, true, kStart}).next;
    CHECK(sessionAudioEnabled(refreshSession(waiting, activated, at(kStart + 1, true))));
}
