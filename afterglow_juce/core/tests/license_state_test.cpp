// State machine tests. The full transition table is written out below as data: it is the
// spec, so any change to a transition must change this table on purpose.
#include "afterglow/license_state.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>

using afterglow::allowsNewSession;
using afterglow::apply;
using afterglow::Event;
using afterglow::EventKind;
using afterglow::LicenseState;
using afterglow::Snapshot;

namespace {

using S = LicenseState;
using E = EventKind;

// Column order of the table below.
constexpr S kStates[] = {S::Loading,  S::Unlicensed,     S::Trial,
                         S::Licensed, S::GracePeriod,    S::Expired,
                         S::Revoked,  S::FloatingLeased, S::FloatingLeaseLost};
constexpr std::size_t kStateCount = sizeof(kStates) / sizeof(kStates[0]);

constexpr S Ld = S::Loading, Un = S::Unlicensed, Tr = S::Trial, Li = S::Licensed,
            Gr = S::GracePeriod, Ex = S::Expired, Rv = S::Revoked, Fl = S::FloatingLeased,
            Lo = S::FloatingLeaseLost;

struct Row {
    E event;
    bool floating;
    bool fresh;          // the token answers this process's own request (see Event::fresh)
    S next[kStateCount]; // next state from each column of kStates
};

constexpr bool F = false, T = true;

// clang-format off
//                    floating fresh  from: Ld  Un  Tr  Li  Gr  Ex  Rv  Fl  Lo
const Row kTable[] = {
    {E::CacheEmpty,       F, F, {Un, Un, Tr, Li, Gr, Ex, Rv, Fl, Lo}},
    {E::LoadFailed,       F, F, {Un, Un, Tr, Li, Gr, Ex, Rv, Fl, Lo}},
    {E::TrialStarted,     F, T, {Tr, Tr, Tr, Tr, Tr, Tr, Tr, Tr, Tr}},
    {E::TrialStarted,     F, F, {Tr, Un, Tr, Tr, Tr, Ex, Rv, Tr, Lo}},
    {E::Activated,        F, T, {Li, Li, Li, Li, Li, Li, Li, Li, Li}},
    {E::Activated,        T, T, {Fl, Fl, Fl, Fl, Fl, Fl, Fl, Fl, Fl}},
    {E::Activated,        F, F, {Li, Un, Tr, Li, Gr, Ex, Rv, Fl, Lo}},
    {E::Activated,        T, F, {Fl, Un, Tr, Li, Gr, Ex, Rv, Fl, Lo}},
    {E::Validated,        F, T, {Li, Li, Li, Li, Li, Li, Li, Li, Li}},
    {E::Validated,        F, F, {Li, Un, Tr, Li, Gr, Ex, Rv, Fl, Lo}},
    {E::ValidationFailed, F, F, {Ld, Un, Tr, Li, Gr, Ex, Rv, Fl, Lo}},
    {E::RefreshDue,       F, F, {Ld, Un, Tr, Gr, Gr, Ex, Rv, Fl, Lo}},
    {E::GraceExpired,     F, F, {Ld, Un, Tr, Li, Ex, Ex, Rv, Fl, Lo}},
    {E::Expired,          F, F, {Ex, Ex, Ex, Ex, Ex, Ex, Rv, Ex, Ex}},
    {E::Revoked,          F, F, {Rv, Rv, Rv, Rv, Rv, Rv, Rv, Rv, Rv}},
    {E::LeaseAcquired,    F, T, {Ld, Un, Tr, Li, Gr, Ex, Rv, Fl, Lo}},
    {E::LeaseAcquired,    F, F, {Ld, Un, Tr, Li, Gr, Ex, Rv, Fl, Lo}},
    {E::LeaseAcquired,    T, T, {Fl, Fl, Fl, Fl, Fl, Fl, Fl, Fl, Fl}},
    {E::LeaseAcquired,    T, F, {Fl, Un, Tr, Li, Gr, Ex, Rv, Fl, Lo}},
    {E::LeaseRenewFailed, F, F, {Lo, Un, Tr, Li, Gr, Ex, Rv, Lo, Lo}},
    {E::LeaseRenewFailed, F, T, {Lo, Lo, Lo, Lo, Lo, Lo, Lo, Lo, Lo}},
    {E::Deactivated,      F, F, {Un, Un, Un, Un, Un, Un, Un, Un, Un}},
    {E::NotActivated,     F, F, {Un, Un, Tr, Un, Un, Un, Rv, Lo, Lo}},
    {E::NotFound,         F, F, {Un, Un, Un, Un, Un, Un, Un, Un, Un}},
    {E::ClockRolledBack,  F, F, {Ex, Un, Ex, Ex, Ex, Ex, Rv, Ex, Ex}},
};
// clang-format on

// Events that warn the user when they change the state.
bool isWarning(E e) {
    return e == E::RefreshDue || e == E::GraceExpired || e == E::Expired || e == E::Revoked ||
           e == E::LeaseRenewFailed || e == E::LoadFailed || e == E::NotActivated ||
           e == E::NotFound || e == E::ClockRolledBack;
}

// Events whose outcome depends on the floating flag, and on whether the token is fresh.
bool floatingMatters(E e) {
    return e == E::Activated || e == E::LeaseAcquired;
}
bool freshMatters(E e) {
    return e == E::Activated || e == E::Validated || e == E::LeaseAcquired ||
           e == E::TrialStarted || e == E::LeaseRenewFailed;
}

} // namespace

TEST_CASE("every transition matches the table", "[state]") {
    for (const Row& row : kTable) {
        for (std::size_t i = 0; i < kStateCount; ++i) {
            for (const bool floating : {false, true}) {
                for (const bool fresh : {false, true}) {
                    if ((floating != row.floating && floatingMatters(row.event)) ||
                        (fresh != row.fresh && freshMatters(row.event))) {
                        continue;
                    }
                    CAPTURE(afterglow::toString(kStates[i]), static_cast<int>(row.event), floating,
                            fresh);
                    const auto t =
                        apply(Snapshot{kStates[i]}, Event{row.event, floating, fresh, 0});
                    CHECK(t.next.state == row.next[i]);
                    CHECK(t.changed == (row.next[i] != kStates[i]));
                    CHECK(t.showNotice == (t.changed && isWarning(row.event)));
                }
            }
        }
    }
}

TEST_CASE("the table covers every event", "[state]") {
    for (int e = 0; e <= static_cast<int>(E::ClockRolledBack); ++e) {
        bool found = false;
        for (const Row& row : kTable) {
            found = found || static_cast<int>(row.event) == e;
        }
        CAPTURE(e);
        CHECK(found);
    }
}

// Losing the lease records when, for the sessions' cap, whichever event lost it.
TEST_CASE("losing a lease records when", "[state]") {
    for (const E e : {E::LeaseRenewFailed, E::NotActivated}) {
        const auto t = apply(Snapshot{S::FloatingLeased}, Event{e, true, true, 1234});
        CAPTURE(static_cast<int>(e));
        CHECK(t.next.state == S::FloatingLeaseLost);
        CHECK(t.next.leaseLostAtMs == 1234);
    }
    // Already lost: a second failure keeps the first time.
    const Snapshot lost{S::FloatingLeaseLost, 1000};
    CHECK(apply(lost, Event{E::LeaseRenewFailed, true, true, 9000}).next.leaseLostAtMs == 1000);
}

// The review's reproduction: the cached VALID token read back after a revocation must not
// undo it; a fresh reply from the server can.
TEST_CASE("only a fresh token lifts a revocation", "[state]") {
    const Snapshot revoked{S::Revoked};
    CHECK(apply(revoked, Event{E::Validated, false, false, 0}).next.state == S::Revoked);
    CHECK(apply(revoked, Event{E::Activated, false, false, 0}).next.state == S::Revoked);
    CHECK(apply(revoked, Event{E::Validated, false, true, 0}).next.state == S::Licensed);
    CHECK(apply(revoked, Event{E::LeaseAcquired, true, true, 0}).next.state == S::FloatingLeased);
}

TEST_CASE("which states admit a new session", "[state]") {
    // clang-format off
    const bool admits[kStateCount] = {false, false, true, true, true, false, false, true, false};
    // clang-format on
    for (std::size_t i = 0; i < kStateCount; ++i) {
        CAPTURE(afterglow::toString(kStates[i]));
        CHECK(allowsNewSession(Snapshot{kStates[i]}) == admits[i]);
    }
}
