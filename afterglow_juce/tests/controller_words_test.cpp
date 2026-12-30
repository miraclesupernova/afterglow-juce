// What the controller last answered, against a licence that has moved on without it: another
// format of the plugin, the server or the clock changed it, and the old words would be wrong.
#include "juce_harness.hpp"

#include <catch2/catch_test_macros.hpp>
#include <stdexcept>

using afterglow::LicenseState;
using afterglow::Outcome;
using afterglow::juce_adapter::Action;
using afterglow::juce_adapter::LicenseController;
using afterglow::juce_adapter::resultMessage;
using namespace afterglow::test;

namespace {
constexpr std::int64_t kNow = 1'795'780'800;

/// Two formats of one plugin on one computer.
struct TwoFormats {
    FakeClock server{kNow};
    FakeClock machine{kNow};
    FakeApi api{server};
    std::shared_ptr<SharedFile> file = std::make_shared<SharedFile>();
    LicenseController ours{[this] { return backend(); }};
    LicenseController other{[this] { return backend(); }};

    std::unique_ptr<FakeBackend> backend() {
        return std::make_unique<FakeBackend>(api, machine, api, file);
    }
    /// Has our worker look round now, as it does within a minute, with no command of ours.
    void lookRound() {
        afterglow::ContentKey key{};
        key.fill(1);
        const auto sealed = sealedContent(key, "x");
        (void)ours.openContent(sealed.data(), sealed.size());
    }
    void otherActivates(const char* serial) {
        other.activate(serial);
        REQUIRE(waitFor([&] { return other.view().snapshot.state == LicenseState::Licensed; }));
    }
};
} // namespace

TEST_CASE("controller: a refusal isn't said under a licence another format brought",
          "[controller]") {
    TwoFormats f;
    f.api.addLicense("SERIAL-1");
    f.ours.activate("WRONG");
    REQUIRE(waitFor([&] { return !f.ours.view().busy; }));
    REQUIRE(f.ours.view().last.code == "NOT_FOUND");
    REQUIRE(resultMessage(f.ours.view()).isNotEmpty());
    f.otherActivates("SERIAL-1");
    f.lookRound();
    REQUIRE(waitFor([&] { return f.ours.view().snapshot.state == LicenseState::Licensed; }));
    CHECK(f.ours.view().last.kind == Outcome::Kind::Idle);
    CHECK(f.ours.view().lastAction == Action::Nothing);
    CHECK(resultMessage(f.ours.view()).isEmpty());
}

TEST_CASE("controller: a success isn't said under a licence revoked since", "[controller]") {
    TwoFormats f;
    auto& licence = f.api.addLicense("SERIAL-1");
    f.ours.activate("SERIAL-1");
    f.ours.checkNow();
    REQUIRE(waitFor([&] { return !f.ours.view().busy; }));
    REQUIRE(resultMessage(f.ours.view()).contains("your licence is active"));
    REQUIRE(waitFor([&] { return !f.ours.ticking(); }));
    licence.code = "REVOKED";
    f.server.advance(2 * 86'400);
    f.machine.advance(2 * 86'400);
    f.lookRound();
    REQUIRE(waitFor([&] { return f.ours.view().snapshot.state == LicenseState::Revoked; }));
    CHECK(resultMessage(f.ours.view()).isEmpty());
}

TEST_CASE("controller: a sign-in ends when a licence came another way", "[controller]") {
    TwoFormats f;
    f.api.addLicense("SERIAL-1");
    f.api.grantInterval = 1; // seconds, and the worker's are real ones
    f.ours.signInWithAccount();
    REQUIRE(waitFor([&] { return f.ours.view().signIn.has_value(); }));
    const std::string code = f.ours.view().signIn->userCode;
    f.otherActivates("SERIAL-1");
    REQUIRE(waitFor([&] { return f.ours.view().snapshot.state == LicenseState::Licensed; }));
    CHECK(waitFor([&] { return !f.ours.view().signIn; }));
    CHECK(f.api.grantEnded(code)); // at the server too
}

TEST_CASE("controller: a trial's user may sign in to a licence", "[controller]") {
    TwoFormats f;
    f.api.grantInterval = 1;
    f.ours.startTrial({});
    f.ours.signInWithAccount(); // at once: before the worker has looked round
    REQUIRE(waitFor([&] { return f.ours.view().signIn.has_value(); }));
    REQUIRE(f.ours.view().snapshot.state == LicenseState::Trial);
    REQUIRE(waitFor(
        [&] {
            f.machine.advance(1); // the polls go by this clock
            return f.api.calls("/device_grants/poll") >= 2;
        },
        15'000));
    CHECK(f.ours.view().signIn); // still waiting for the browser
}

TEST_CASE("controller: the beta choice is confirmed", "[controller]") {
    TwoFormats f;
    f.ours.setBetaUpdates(true);
    REQUIRE(waitFor([&] { return !f.ours.view().busy; }));
    CHECK(f.ours.view().last.kind == Outcome::Kind::Ok);
    const auto on = resultMessage(f.ours.view());
    CHECK(on.isNotEmpty());
    f.ours.setBetaUpdates(false);
    REQUIRE(waitFor([&] { return !f.ours.view().busy; }));
    CHECK(resultMessage(f.ours.view()).isNotEmpty());
    CHECK(resultMessage(f.ours.view()) != on);
}

// The plugin's own code runs on the worker: when it throws, the window has to say so.
TEST_CASE("controller: a worker that ended says why, and so does every command", "[controller]") {
    FakeClock clock{kNow};
    FakeApi api{clock};
    LicenseController c([]() -> std::unique_ptr<FakeBackend> { throw std::runtime_error("x"); });
    c.activate("SERIAL-1"); // starts it, and waits for an answer nobody gives
    REQUIRE(waitFor([&] { return !c.view().busy; }));
    CHECK(c.view().snapshot.state == LicenseState::Unlicensed);
    CHECK(c.published().state == LicenseState::Unlicensed);
    CHECK(c.view().last.code == afterglow::outcome::kBadConfig);
    CHECK(resultMessage(c.view()).isNotEmpty());
    c.checkNow();
    CHECK_FALSE(c.view().busy);
    CHECK(c.view().lastAction == Action::Check);
    CHECK(resultMessage(c.view()).isNotEmpty());

    LicenseController later([&]() -> std::unique_ptr<FakeBackend> {
        auto b = std::make_unique<FakeBackend>(api, clock, api);
        b->onLook = [] { throw std::runtime_error("x"); }; // after the licence was read
        return b;
    });
    later.start();
    REQUIRE(waitFor([&] { return later.view().last.code == afterglow::outcome::kStopped; }));
    CHECK_FALSE(later.view().busy);
    CHECK(resultMessage(later.view()) ==
          "Something went wrong and licensing has stopped. Quit your DAW and open it again.");
}

TEST_CASE("controller: a borrow the file never got isn't called done", "[controller]") {
    TwoFormats f;
    f.api.addLicense("SERIAL-F").floating = true;
    f.ours.activate("SERIAL-F");
    REQUIRE(waitFor([&] { return f.ours.view().snapshot.state == LicenseState::FloatingLeased; }));
    f.file->failWrites = true;
    f.ours.borrow(3 * 86'400);
    REQUIRE(
        waitFor([&] { return f.ours.view().lastAction == Action::Borrow && !f.ours.view().busy; }));
    CHECK(resultMessage(f.ours.view()).startsWith("Borrowed, but not saved"));
}
