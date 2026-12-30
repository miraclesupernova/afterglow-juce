// Closing on whichever thread the host likes, and with a worker that can't be hurried: nothing
// the message thread or the worker still holds may reach what is gone, and nobody waits for long.
#include "feedback_server.hpp"
#include "juce_harness.hpp"

#include <catch2/catch_test_macros.hpp>
#include <thread>

using afterglow::LicenseState;
using afterglow::juce_adapter::FeedbackOutbox;
using afterglow::juce_adapter::LicenseController;
using namespace afterglow::test;

namespace {
constexpr std::int64_t kNow = 1'795'780'800;

/// The message thread, inside a message about the object, while another thread destroys it.
struct Destroyer final : juce::ChangeListener {
    explicit Destroyer(std::function<void()> destroyObject) : destroy(std::move(destroyObject)) {}
    ~Destroyer() override {
        if (host.joinable()) {
            host.join();
        }
    }
    void changeListenerCallback(juce::ChangeBroadcaster*) override {
        if (host.joinable() || !armed) {
            return;
        }
        host = std::thread([this] {
            destroy();
            gone = true;
        });
        juce::Thread::sleep(300); // the host has long called the destructor
        goneMeanwhile = gone.load();
    }
    std::function<void()> destroy;
    std::thread host;
    bool armed = false;
    std::atomic<bool> gone{false};
    bool goneMeanwhile = false;
};

/// A way to hold a worker inside code of the seller's.
struct Gate {
    juce::WaitableEvent open{true};
    std::atomic<bool> shut{false};
    std::atomic<bool> inside{false};
    void pass() {
        if (shut.load()) {
            inside = true;
            open.wait(60'000);
        }
    }
};
} // namespace

TEST_CASE("closing: a host's own thread waits for the message that is using the controller",
          "[closing]") {
    FakeClock clock{kNow};
    FakeApi api{clock};
    auto c = std::make_unique<LicenseController>(
        [&] { return std::make_unique<FakeBackend>(api, clock, api); });
    Destroyer d([&] { c.reset(); });
    c->addChangeListener(&d);
    d.armed = true;
    c->start();
    REQUIRE(waitFor([&] { return d.gone.load(); }));
    CHECK_FALSE(d.goneMeanwhile);
}

TEST_CASE("closing: a View on its way when the controller goes finds nobody", "[closing]") {
    FakeClock clock{kNow};
    FakeApi api{clock};
    api.addLicense("S");
    for (int i = 0; i < 25; ++i) {
        auto c = std::make_unique<LicenseController>(
            [&] { return std::make_unique<FakeBackend>(api, clock, api); });
        c->activate("S"); // Views, and a change broadcast, some still in the queue at the end
        std::thread host([&] {
            juce::Thread::sleep(i % 5);
            c.reset();
        });
        juce::MessageManager::getInstance()->runDispatchLoopUntil(10);
        host.join();
    }
    juce::MessageManager::getInstance()->runDispatchLoopUntil(50);
    SUCCEED("nothing touched a controller that was gone");
}

TEST_CASE("closing: a listener may destroy the controller", "[closing]") {
    FakeClock clock{kNow};
    FakeApi api{clock};
    auto c = std::make_unique<LicenseController>(
        [&] { return std::make_unique<FakeBackend>(api, clock, api); });
    struct Closes final : juce::ChangeListener {
        std::unique_ptr<LicenseController>* it = nullptr;
        void changeListenerCallback(juce::ChangeBroadcaster*) override { it->reset(); }
    } closes;
    closes.it = &c;
    c->addChangeListener(&closes);
    c->start();
    CHECK(waitFor([&] { return c == nullptr; }));
}

// The seller's search for an earlier licence, say, on a network drive that is gone.
TEST_CASE("closing: a worker that can't be hurried is let go, and leaves the seat alone",
          "[closing]") {
    FakeClock clock{kNow};
    FakeApi api{clock};
    api.addLicense("F", true);
    const auto file = std::make_shared<SharedFile>();
    const auto gate = std::make_shared<Gate>();
    auto backendLives = std::make_shared<int>(0);
    const std::weak_ptr<int> lives = backendLives;
    auto c = std::make_unique<LicenseController>([&, owned = std::move(backendLives)]() mutable {
        auto b = std::make_unique<FakeBackend>(api, clock, api, file);
        b->onLook = [gate, o = std::move(owned)] { gate->pass(); };
        return b;
    });
    c->activate("F");
    REQUIRE(waitFor([&] { return c->view().snapshot.state == LicenseState::FloatingLeased; }));
    gate->shut = true;
    c->checkNow();
    REQUIRE(waitFor([&] { return gate->inside.load(); }));

    const auto t0 = juce::Time::getMillisecondCounter();
    c.reset();
    const auto took = juce::Time::getMillisecondCounter() - t0;
    CHECK(took >= LicenseController::kCloseMs - 100);
    CHECK(took < LicenseController::kCloseMs + 4'000);
    CHECK_FALSE(lives.expired()); // still in the hook, neither killed nor its things destroyed

    // The plugin is loaded again meanwhile, on the same licence file.
    LicenseController again([&] { return std::make_unique<FakeBackend>(api, clock, api, file); });
    again.start();
    REQUIRE(waitFor([&] { return again.view().snapshot.state == LicenseState::FloatingLeased; }));
    gate->open.signal();
    REQUIRE(waitFor([&] { return lives.expired(); })); // it ended by itself
    CHECK(api.calls("/release") == 0);                 // the seat is the second one's now
    CHECK(again.published().state == LicenseState::FloatingLeased);
}

TEST_CASE("closing: a feedback message's answer waits for nobody who has gone",
          "[closing][feedback]") {
    FeedbackServer server;
    server.hold();
    auto outbox = std::make_unique<FeedbackOutbox>(server.ports());
    Destroyer d([&] { outbox.reset(); });
    outbox->setDraft({FeedbackOutbox::Kind::Bug, "Hello", {}});
    outbox->addChangeListener(&d);
    outbox->send();
    d.armed = true; // the next change is the answer, which a message brings
    server.release();
    REQUIRE(waitFor([&] { return d.gone.load(); }));
    CHECK_FALSE(d.goneMeanwhile);
}
