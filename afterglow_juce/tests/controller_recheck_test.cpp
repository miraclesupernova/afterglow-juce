// What the controller publishes is verified where it is published, apart from the core's own
// recheck: a token spoilt in memory stops new instances, never one that plays.
#include "juce_harness.hpp"

#include <catch2/catch_test_macros.hpp>
#include <mutex>
#include <utility>

using afterglow::LicenseState;
using afterglow::juce_adapter::LicenseController;
using namespace afterglow::test;

namespace {
constexpr std::int64_t kNow = 1'795'780'800;

/// The fake API, or no connection.
class Line final : public afterglow::Transport {
  public:
    explicit Line(FakeApi& api) : api_(api) {}
    std::atomic<bool> down{false};
    afterglow::HttpResponse send(const afterglow::HttpRequest& request) override {
        return down ? afterglow::HttpResponse{} : api_.send(request);
    }

  private:
    FakeApi& api_;
};

/// An activated controller, whose worker runs what the test arms, once, as it goes round.
struct Rig {
    FakeClock server{kNow};
    FakeClock machine{kNow};
    FakeApi api{server};
    Line line{api};
    FakeBackend* backend = nullptr; ///< The worker's.
    std::mutex mutex;
    std::function<void()> armed;
    std::atomic<int> looks{0}; ///< Since the licence was in hand.
    std::unique_ptr<LicenseController> controller;

    explicit Rig(bool trial = false) {
        api.addLicense("SERIAL-1");
        controller = std::make_unique<LicenseController>([this] {
            auto b = std::make_unique<FakeBackend>(api, machine, line);
            backend = b.get();
            b->onLook = [this] {
                looks += afterglow::allowsNewSession(backend->licensing().snapshot()) ? 1 : 0;
                const std::lock_guard<std::mutex> lock(mutex);
                if (auto run = std::exchange(armed, nullptr)) {
                    run();
                }
            };
            return b;
        });
        controller->start();
        if (trial) {
            controller->startTrial({});
        } else {
            controller->activate("SERIAL-1");
        }
        REQUIRE(
            waitFor([&] { return settled(trial ? LicenseState::Trial : LicenseState::Licensed); }));
        // The first look is the activation's own View; by the second, a tick has run and the
        // core's next recheck is an hour away.
        REQUIRE(waitFor([this] { return looks >= 2; }));
    }
    bool settled(LicenseState s) const {
        return controller->view().snapshot.state == s && !controller->view().busy;
    }
    LicenseState published() const { return controller->published().state; }
    /// Runs f on the worker at its next look.
    void onWorker(std::function<void()> f) {
        const std::lock_guard<std::mutex> lock(mutex);
        armed = std::move(f);
    }
    void spoilToken() {
        const_cast<std::string&>(backend->licensing().token()) = "not a token"; // see the core's
    }
    LicenseState inCore() const { return backend->licensing().snapshot().state; }
};
} // namespace

TEST_CASE("controller recheck: a spoilt token is not published as a licence", "[controller]") {
    Rig r;
    const auto playing = afterglow::startSession(r.controller->published());
    REQUIRE(afterglow::sessionAudioEnabled(playing));
    r.line.down = true;
    std::atomic<LicenseState> core{LicenseState::Loading};
    r.onWorker([&] {
        r.spoilToken();
        core = r.inCore();
    });
    r.controller->checkNow(); // its answer's View may be made before the token is spoilt
    REQUIRE(waitFor([&] { return core != LicenseState::Loading; }));
    r.controller->checkNow();
    REQUIRE(waitFor([&] { return r.settled(LicenseState::Expired); }));
    CHECK(core == LicenseState::Licensed); // the core hadn't looked again yet
    CHECK(r.published() == LicenseState::Expired);

    CHECK_FALSE(afterglow::sessionAudioEnabled(afterglow::startSession(r.controller->published())));
    for (const bool transport : {true, false}) {
        const auto on = afterglow::refreshSession(playing, r.controller->published(),
                                                  {LicenseController::nowMs(), transport});
        CHECK(afterglow::sessionAudioEnabled(on));
    }

    r.line.down = false; // the server's answer brings a good token
    r.controller->checkNow();
    REQUIRE(waitFor([&] { return r.settled(LicenseState::Licensed); }));
    CHECK(r.published() == LicenseState::Licensed);
}

TEST_CASE("controller recheck: a denial is not published as a licence", "[controller]") {
    Rig r;
    r.api.license(r.controller->view().licenseId).code = "REVOKED";
    r.controller->checkNow();
    REQUIRE(waitFor([&] { return r.settled(LicenseState::Revoked); }));
    r.line.down = true;
    std::atomic<bool> forged{false};
    r.onWorker([&] {
        const_cast<afterglow::Snapshot&>(r.backend->licensing().snapshot()).state =
            LicenseState::Licensed;
        forged = true;
    });
    r.controller->checkNow();
    REQUIRE(waitFor([&] { return forged.load(); }));
    r.controller->checkNow();
    CHECK(waitFor([&] { return r.settled(LicenseState::Expired); }));
}

// A denied trial is verified here too, from both of its tokens (afterglow/trial.hpp).
TEST_CASE("controller recheck: a revoked trial is not published as a trial", "[controller]") {
    Rig r(true);
    r.api.license(r.controller->view().licenseId).code = "REVOKED";
    r.controller->checkNow();
    REQUIRE(waitFor([&] { return r.settled(LicenseState::Revoked); }));
    r.line.down = true;
    std::atomic<LicenseState> core{LicenseState::Loading};
    r.onWorker([&] {
        // The claims too, so that the core goes by them until its own recheck, an hour away.
        const auto& l = r.backend->licensing();
        const_cast<afterglow::Snapshot&>(l.snapshot()).state = LicenseState::Trial;
        auto& claims = *const_cast<std::optional<afterglow::Claims>&>(l.claims());
        claims.valid = claims.trial = true;
        claims.code = "VALID";
        claims.exp = claims.trialUntil = kNow + 365 * 24 * 60 * 60;
        core = r.inCore();
    });
    r.controller->checkNow();
    REQUIRE(waitFor([&] { return core != LicenseState::Loading; }));
    core = LicenseState::Loading;
    r.onWorker([&] { core = r.inCore(); });
    r.controller->checkNow();
    CHECK(waitFor([&] { return r.settled(LicenseState::Expired); }));
    REQUIRE(waitFor([&] { return core != LicenseState::Loading; }));
    CHECK(core == LicenseState::Trial); // the core still believes it
}

TEST_CASE("controller recheck: a trial denied its seat goes on", "[controller]") {
    Rig r(true);
    r.api.license(r.controller->view().licenseId).code = "NOT_ACTIVATED";
    r.controller->checkNow();
    REQUIRE(waitFor([&] {
        return r.controller->view().last.code == "NOT_ACTIVATED" && !r.controller->view().busy;
    }));
    CHECK(r.published() == LicenseState::Trial);
}

TEST_CASE("controller recheck: at least hourly, with nothing else to publish", "[controller]") {
    Rig r;
    r.line.down = true;
    r.onWorker([&] {
        r.spoilToken();
        r.machine.advance(60 * 60 + 1);
    });
    r.controller->checkNow();
    CHECK(waitFor([&] { return r.published() == LicenseState::Expired; }));
}
