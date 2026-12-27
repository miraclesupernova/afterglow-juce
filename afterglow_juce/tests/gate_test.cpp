// LicenseGate's ramp, and the words the screens show.
#include "juce_harness.hpp"

#include <catch2/catch_test_macros.hpp>

using afterglow::juce_adapter::LicenseGate;

namespace {
/// Runs blocks of ones through the gate; returns every output sample of channel 0.
std::vector<float> run(LicenseGate& g, bool enabled, int blocks, int size = 32) {
    std::vector<float> out;
    juce::AudioBuffer<float> b(2, size);
    for (int i = 0; i < blocks; ++i) {
        for (int ch = 0; ch < 2; ++ch) {
            juce::FloatVectorOperations::fill(b.getWritePointer(ch), 1.0F, size);
        }
        g.process(b, enabled);
        out.insert(out.end(), b.getReadPointer(0), b.getReadPointer(0) + size);
    }
    return out;
}
float biggestStep(const std::vector<float>& s) {
    float most = 0;
    for (std::size_t i = 1; i < s.size(); ++i) {
        most = std::max(most, std::abs(s[i] - s[i - 1]));
    }
    return most;
}
} // namespace

TEST_CASE("gate: open from the first block, ramping down and up without a click", "[gate]") {
    LicenseGate g;
    g.prepare(48'000.0);
    const auto open = run(g, true, 4);
    CHECK_FALSE(*std::min_element(open.begin(), open.end()) < 1.0F); // pending sessions play
    const auto down = run(g, false, 40); // 1280 samples, past the 720-sample ramp
    CHECK_FALSE(down.back() > 0.0F);
    CHECK(down[600] > 0.0F); // still ramping 12.5 ms in: not cut
    CHECK(biggestStep(down) < 0.01F);
    const auto silent = run(g, false, 2);
    CHECK_FALSE(*std::max_element(silent.begin(), silent.end()) > 0.0F);
    const auto up = run(g, true, 40);
    CHECK_FALSE(up.back() < 1.0F);
    CHECK(biggestStep(up) < 0.01F);
}

TEST_CASE("gate: a host that processes in double", "[gate]") {
    LicenseGate g;
    g.prepare(48'000.0);
    juce::AudioBuffer<double> b(2, 1'024); // longer than the ramp's 720 samples
    for (int ch = 0; ch < 2; ++ch) {
        juce::FloatVectorOperations::fill(b.getWritePointer(ch), 1.0, b.getNumSamples());
    }
    g.process(b, false);
    for (int ch = 0; ch < 2; ++ch) {
        CHECK(b.getSample(ch, 0) > 0.99);
        CHECK(b.getSample(ch, 360) > 0.4);
        CHECK(b.getSample(ch, 360) < 0.6);
        CHECK_FALSE(b.getSample(ch, 1'023) > 0.0);
    }
}

TEST_CASE("words: every state has a headline, every outcome code a sentence", "[words]") {
    using afterglow::LicenseState;
    using afterglow::Outcome;
    afterglow::juce_adapter::View v;
    for (int s = 0; s <= static_cast<int>(LicenseState::FloatingLeaseLost); ++s) {
        v.snapshot.state = static_cast<LicenseState>(s);
        CHECK(afterglow::juce_adapter::headline(v, 0).isNotEmpty());
    }
    v.snapshot.state = LicenseState::Trial;
    v.claims = afterglow::Claims{};
    v.claims->exp = 9 * 86'400 + 5;
    CHECK(afterglow::juce_adapter::headline(v, 0) == "Trial: 10 days left");
    v.snapshot.state = LicenseState::Expired; // a trial whose end the clock guard brought
    v.claims->trial = true;
    CHECK(afterglow::juce_adapter::headline(v, 0) == "Your trial has ended");
    // A valid token that ran out offline before the trial's own end: it needs a connection.
    // Not a denial, and not without the server's trial_until (both mean it ended).
    v.claims->trialUntil = 20 * 86'400;
    CHECK(afterglow::juce_adapter::headline(v, 0) == "Your trial has ended"); // a denial
    v.claims->valid = true;
    CHECK(afterglow::juce_adapter::headline(v, 0).startsWith("Your trial needs a connection"));
    CHECK(afterglow::juce_adapter::nextScreenChange(v, 0) == 20 * 86'400);
    CHECK(afterglow::juce_adapter::headline(v, 20 * 86'400) == "Your trial has ended");
    v.claims->trialUntil = 0;
    CHECK(afterglow::juce_adapter::headline(v, 0) == "Your trial has ended"); // an older server
    v.claims->valid = false;
    v.clockBehind = true;
    CHECK(afterglow::juce_adapter::headline(v, 0) == "This computer's clock is behind");
    v.claims.reset();
    CHECK(afterglow::juce_adapter::headline(v, 0).startsWith("This computer's clock is behind"));
    v.clockBehind = false;
    CHECK(afterglow::juce_adapter::headline(v, 0) == "Your licence has expired");
    Outcome o;
    CHECK(afterglow::juce_adapter::outcomeMessage(o).isEmpty()); // Idle
    o.kind = Outcome::Kind::Ok;
    o.code = "VALID";
    CHECK(afterglow::juce_adapter::outcomeMessage(o).isEmpty());
    o.code = "FILE_NOT_SAVED"; // a new seat is held and saved later; one given back is gone
    CHECK(afterglow::juce_adapter::outcomeMessage(o).startsWith("Activated, but"));
    o.kind = Outcome::Kind::Failed;
    CHECK(afterglow::juce_adapter::outcomeMessage(o).startsWith("The seat is free, but"));
    o.kind = Outcome::Kind::Denied;
    for (const char* code :
         {"NOT_FOUND", "SERIAL_MALFORMED", "TOO_MANY_ACTIVATIONS", "NO_SEATS_AVAILABLE",
          "TRIAL_USED", "EXPIRED", "SUSPENDED", "REVOKED", "NOT_ACTIVATED"}) {
        o.code = code;
        CHECK_FALSE(afterglow::juce_adapter::outcomeMessage(o).contains("Something went wrong"));
    }
    o.code = "SOMETHING_NEW";
    CHECK(afterglow::juce_adapter::outcomeMessage(o).contains("SOMETHING_NEW"));
    o.kind = Outcome::Kind::Unreachable;
    CHECK(afterglow::juce_adapter::outcomeMessage(o).contains("reach"));
    o.code.clear(); // nothing came back
    CHECK(afterglow::juce_adapter::outcomeMessage(o) ==
          "Couldn't reach the licence server. Check your connection and try again.");
    o.code = "RATE_LIMITED"; // the server answered: the connection is fine
    CHECK(afterglow::juce_adapter::outcomeMessage(o) ==
          "Too many attempts. Wait a minute, then try again.");
}

TEST_CASE("words: an action's success says what it did; a seat given back says so", "[words]") {
    using afterglow::LicenseState;
    using afterglow::Outcome;
    using afterglow::juce_adapter::Action;
    using afterglow::juce_adapter::detailsLine;
    using afterglow::juce_adapter::headline;
    using afterglow::juce_adapter::resultMessage;
    afterglow::juce_adapter::View v;
    CHECK(resultMessage(v).isEmpty()); // nothing asked yet
    v.last.kind = Outcome::Kind::Ok;
    v.lastAtUnix = 1'795'780'800;
    v.lastAction = Action::Check;
    v.snapshot.state = LicenseState::Licensed;
    CHECK(resultMessage(v).startsWith("Checked with the licence server at "));
    CHECK(resultMessage(v).endsWith("your licence is active."));
    v.snapshot.state = LicenseState::FloatingLeased;
    CHECK(resultMessage(v).endsWith("your seat is renewed."));
    v.lastAction = Action::Release;
    CHECK(resultMessage(v) == "Others can use the seat now.");
    v.lastAction = Action::Deactivate;
    CHECK(resultMessage(v).contains("serial"));
    v.lastAction = Action::Activate;
    CHECK(resultMessage(v).isEmpty()); // the headline says it
    v.lastAction = Action::Check;
    v.last.kind = Outcome::Kind::Unreachable;
    CHECK(resultMessage(v).contains("reach"));

    const std::int64_t now = 1'795'780'800;
    v.claims = afterglow::Claims{};
    v.claims->leaseUntil = now + 900;
    v.licenseId = "lic_1";
    CHECK(detailsLine(v, now).startsWith("Your seat renews while the plugin is open"));
    CHECK(detailsLine(v, now).endsWith("\nLicence lic_1"));
    v.claims->leaseUntil = now + 3 * 86'400;
    CHECK(detailsLine(v, now).startsWith("Borrowed until "));
    v.snapshot.state = LicenseState::FloatingLeaseLost;
    v.seatGivenBack = true;
    CHECK(headline(v, now).startsWith("Seat given back"));
    CHECK(detailsLine(v, now).contains("Take a seat"));
    v.borrowHeldUntil = now + 2 * 86'400; // a borrow given back early still counts until then
    CHECK(detailsLine(v, now).startsWith("Given back early: others can use the seat from "));
    CHECK(detailsLine(v, now).contains("only the seller can remove it"));
    v.borrowHeldUntil = 0;
    v.seatGivenBack = false;
    CHECK(headline(v, now) == "No seat free");

    v.lastAction = Action::Release;
    v.last = Outcome{};
    v.last.kind = Outcome::Kind::Ok;
    CHECK(resultMessage(v) == "Others can use the seat now.");
    v.last.seatFreesAtUnix = now + 86'400;
    CHECK(resultMessage(v).startsWith("Given back early: others can use the seat from "));
    CHECK(resultMessage(v).endsWith(", when the borrow would have ended."));
    v.lastAction = Action::Deactivate;
    v.last = Outcome{};
    v.last.kind = Outcome::Kind::Refused;
    v.last.code = "BORROWED_SEAT_HELD";
    CHECK(resultMessage(v) == "This computer holds a borrowed seat until the borrow ends; the "
                              "seller can free it sooner.");
    v.borrowHeldUntil = now + 86'400;
    CHECK(resultMessage(v).startsWith("This computer holds a borrowed seat until "));
    CHECK(resultMessage(v).endsWith("; the seller can free it sooner."));
    CHECK_FALSE(resultMessage(v).contains("Something went wrong"));
    v.last.code = "DEACTIVATION_LIMIT"; // the month's self-service deactivations are used
    CHECK(resultMessage(v) ==
          "You've used this month's deactivations for this licence. You can deactivate again "
          "next month, or the seller can deactivate it for you.");
    v.last.resetsAtUnix = now + 86'400; // the answer said when the month's cap resets
    CHECK(resultMessage(v).startsWith(
        "You've used this month's deactivations for this licence. You can deactivate again from "));
    CHECK(resultMessage(v).endsWith(", or the seller can deactivate it for you."));
}

// The controller publishes again at nextScreenChange(), so the screens, dated by the View's
// own nowUnix, change at the moment their words do.
TEST_CASE("words: the next moment the screens change with time alone", "[words]") {
    using afterglow::kNever;
    using afterglow::LicenseState;
    using afterglow::juce_adapter::headline;
    using afterglow::juce_adapter::nextScreenChange;
    constexpr std::int64_t kDay = 86'400;
    const std::int64_t now = 1'000'000;
    afterglow::juce_adapter::View v;
    v.snapshot.state = LicenseState::Licensed;
    CHECK(nextScreenChange(v, now) == kNever);

    v.snapshot.state = LicenseState::Trial;
    v.claims = afterglow::Claims{};
    v.claims->exp = now + 2 * kDay + 5; // 3 days left, then 2 at exp - 2 days
    const std::int64_t at = nextScreenChange(v, now);
    CHECK(at == now + 5);
    CHECK(headline(v, at - 1) == "Trial: 3 days left");
    CHECK(headline(v, at) == "Trial: 2 days left");
    CHECK(nextScreenChange(v, at) == at + kDay);
    v.claims->exp = now + 10; // the last day: the end itself
    CHECK(nextScreenChange(v, now) == now + 10);

    v.snapshot.state = LicenseState::FloatingLeased;
    v.claims->leaseUntil = now + 7 * kDay; // a borrow, read as one until its last day
    v.borrowHeldUntil = now + 7 * kDay;
    CHECK(nextScreenChange(v, now) == now + 6 * kDay);
    CHECK(nextScreenChange(v, now + 6 * kDay) == now + 7 * kDay);
    CHECK(nextScreenChange(v, now + 7 * kDay) == kNever);
}
