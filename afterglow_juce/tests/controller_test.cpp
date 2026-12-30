// LicenseController: its worker loads, runs the UI's commands in order, publishes to the
// audio thread and the UI, and on shutdown gives a seat back without hanging on the network.
#include "juce_harness.hpp"

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <thread>

using afterglow::LicenseState;
using afterglow::juce_adapter::LicenseController;
using namespace afterglow::test;

namespace {
constexpr std::int64_t kNow = 1'795'780'800;

struct Rig {
    FakeClock server{kNow};
    FakeClock machine{kNow};
    FakeApi api{server};
    std::shared_ptr<SharedFile> file = std::make_shared<SharedFile>(); ///< The licence file.
    std::unique_ptr<LicenseController> controller;

    explicit Rig(afterglow::Transport* transport = nullptr) {
        controller = std::make_unique<LicenseController>([this, transport] {
            auto b =
                std::make_unique<FakeBackend>(api, machine, transport ? *transport : api, file);
            backend = b.get();
            if (onBackend) {
                onBackend(*b);
            }
            made = true;
            return b;
        });
    }
    std::atomic<FakeBackend*> backend{nullptr};
    std::atomic<bool> made{false};
    std::function<void(FakeBackend&)> onBackend;
    LicenseState state() const { return controller->view().snapshot.state; }
};

/// Blocks every request until cancelled, as a server that never answers.
class Hanging final : public afterglow::Transport {
  public:
    juce::WaitableEvent cancelled{true};
    std::atomic<int> sent{0};
    afterglow::HttpResponse send(const afterglow::HttpRequest&) override {
        ++sent;
        cancelled.wait(30'000);
        return {};
    }
};
} // namespace

TEST_CASE("controller: nothing happens before start, then the file decides", "[controller]") {
    Rig r;
    juce::MessageManager::getInstance()->runDispatchLoopUntil(50);
    CHECK(r.controller->published().state == LicenseState::Loading);
    CHECK_FALSE(r.made); // no ports, so no IO, before start()
    r.controller->start();
    r.controller->start(); // idempotent
    REQUIRE(waitFor([&] { return r.state() == LicenseState::Unlicensed; }));
    CHECK(r.controller->published().state == LicenseState::Unlicensed);
}

// The computer's ID couldn't be read as the plugin opened, and can be since: the licence is this
// computer's all the same, and the window says who it is.
TEST_CASE("controller: a machine ID that reads later still licenses", "[controller]") {
    Rig r;
    r.onBackend = [](FakeBackend& b) { b.fingerprint().failedReads = 4; };
    r.api.addLicense("SERIAL-1");
    r.controller->start();
    REQUIRE(waitFor([&] { return r.state() != LicenseState::Loading; }));
    for (int i = 0; i < 5 && r.state() != LicenseState::Licensed; ++i) {
        r.controller->activate("SERIAL-1");
        REQUIRE(waitFor([&] { return !r.controller->view().busy; }));
    }
    CHECK(r.state() == LicenseState::Licensed);
    CHECK(r.controller->published().state == LicenseState::Licensed);
    CHECK_FALSE(r.controller->view().diagnostics.device.deviceId.empty());
}

// The seller's mistake shows on the seller's machine, as what it is, before anyone acts.
TEST_CASE("controller: a misconfigured build says so at load", "[controller]") {
    FakeClock clock{kNow};
    FakeApi api{clock};
    LicenseController controller([&] {
        afterglow::ApiConfig config = pluginConfig(api);
        config.productId.clear();
        return std::make_unique<FakeBackend>(std::move(config), clock, api,
                                             std::make_shared<SharedFile>());
    });
    controller.start();
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
    CHECK(controller.view().last.code == afterglow::outcome::kBadConfig);
    CHECK(afterglow::juce_adapter::resultMessage(controller.view()).contains("BAD_CONFIG"));
    controller.activate("SERIAL-1");
    REQUIRE(waitFor([&] { return !controller.view().busy; }));
    CHECK(controller.view().last.code == afterglow::outcome::kBadConfig);
}

TEST_CASE("controller: an activation reaches the audio thread and the UI", "[controller]") {
    Rig r;
    r.api.addLicense("SERIAL-1");
    r.controller->start();
    REQUIRE(waitFor([&] { return r.state() == LicenseState::Unlicensed; }));
    r.controller->activate("SERIAL-1");
    CHECK(r.controller->view().busy); // at once, before the worker has run it
    REQUIRE(
        waitFor([&] { return r.state() == LicenseState::Licensed && !r.controller->view().busy; }));
    CHECK(r.controller->published().state == LicenseState::Licensed);
    CHECK(r.controller->view().last.code == "VALID");
    CHECK_FALSE(r.controller->view().licenseId.empty());
    const auto session = afterglow::startSession(r.controller->published());
    CHECK(afterglow::sessionAudioEnabled(session));
}

TEST_CASE("controller: commands run in order, and a notice is counted", "[controller]") {
    Rig r;
    auto& lic = r.api.addLicense("SERIAL-1");
    r.controller->start();
    r.controller->activate("SERIAL-1");
    r.controller->deactivate();
    REQUIRE(waitFor([&] {
        return !r.controller->view().busy && r.state() == LicenseState::Unlicensed &&
               r.controller->view().last.kind == afterglow::Outcome::Kind::Ok;
    }));
    r.controller->activate("SERIAL-1");
    REQUIRE(waitFor([&] { return r.state() == LicenseState::Licensed; }));
    const auto before = r.controller->noticeSerial();
    lic.code = "REVOKED";
    r.controller->checkNow();
    REQUIRE(waitFor([&] { return r.state() == LicenseState::Revoked; }));
    CHECK(r.controller->noticeSerial() == before + 1);
    CHECK(r.controller->view().notices == before + 1);
    r.controller.reset();
    // The licence's own calls, in order; update checks run beside them.
    std::vector<afterglow::HttpRequest> reqs;
    for (const auto& q : r.api.requests()) {
        if (q.path.find("/updates") == std::string::npos) {
            reqs.push_back(q);
        }
    }
    REQUIRE(reqs.size() == 4);
    CHECK(reqs[0].path == "/v1/client/activations");
    CHECK(reqs[1].path.find("/deactivate") != std::string::npos);
}

TEST_CASE("controller: shutdown gives a floating seat back", "[controller]") {
    Rig r;
    r.api.addLicense("FLOAT-1", true);
    r.controller->start();
    r.controller->activate("FLOAT-1");
    REQUIRE(waitFor([&] { return r.state() == LicenseState::FloatingLeased; }));
    r.controller.reset();
    CHECK(r.api.calls("/release") == 1);
}

TEST_CASE("controller: closing gives the seat back, and the next launch takes one by itself",
          "[controller]") {
    Rig r;
    r.api.addLicense("FLOAT-1", true);
    r.controller->start();
    r.controller->activate("FLOAT-1");
    REQUIRE(waitFor([&] { return r.state() == LicenseState::FloatingLeased; }));
    r.controller.reset(); // the host closes the plugin
    REQUIRE(r.api.calls("/release") == 1);
    // The host opens it again: the same licence file, and no click from the customer.
    r.controller = std::make_unique<LicenseController>(
        [&r] { return std::make_unique<FakeBackend>(r.api, r.machine, r.api, r.file); });
    r.controller->start();
    CHECK(waitFor([&] { return r.state() == LicenseState::FloatingLeased; }));
    CHECK_FALSE(r.controller->view().seatGivenBack);
}

// Another format on this computer borrowed the seat moments ago, before this one's next tick
// read the file: closing this one must not give that borrow back.
TEST_CASE("controller: closing keeps a borrow another format took a moment ago", "[controller]") {
    Rig r;
    r.api.addLicense("FLOAT-1", true);
    r.controller->start();
    r.controller->activate("FLOAT-1");
    REQUIRE(waitFor([&] { return r.state() == LicenseState::FloatingLeased; }));
    LicenseController other( // the other format: its own binary, the same licence file
        [&r] { return std::make_unique<FakeBackend>(r.api, r.machine, r.api, r.file); });
    other.start();
    REQUIRE(waitFor([&] { return other.view().snapshot.state == LicenseState::FloatingLeased; }));
    other.borrow(24 * 60 * 60);
    REQUIRE(waitFor([&] {
        return other.view().lastAction == afterglow::juce_adapter::Action::Borrow &&
               !other.view().busy;
    }));
    r.controller.reset(); // well within a minute: its worker has not ticked since
    CHECK(r.api.calls("/release") == 0);
}

TEST_CASE("controller: shutdown keeps a borrowed seat, held offline until it ends",
          "[controller]") {
    Rig r;
    r.api.addLicense("FLOAT-1", true);
    r.controller->start();
    r.controller->activate("FLOAT-1");
    r.controller->borrow(24 * 60 * 60);
    REQUIRE(waitFor([&] {
        return r.controller->view().lastAction == afterglow::juce_adapter::Action::Borrow &&
               !r.controller->view().busy;
    }));
    REQUIRE(r.state() == LicenseState::FloatingLeased);
    r.controller.reset();
    CHECK(r.api.calls("/release") == 0);
}

TEST_CASE("controller: shutdown does not wait out a request that never answers", "[controller]") {
    Hanging hanging;
    Rig r(&hanging);
    r.onBackend = [&](FakeBackend& b) { b.onCancel = [&] { hanging.cancelled.signal(); }; };
    r.controller->start();
    REQUIRE(waitFor([&] { return r.state() == LicenseState::Unlicensed; }));
    r.controller->activate("SERIAL-1");
    REQUIRE(waitFor([&] { return hanging.sent.load() == 1; }));
    const auto t0 = juce::Time::getMillisecondCounter();
    r.controller.reset(); // joins the worker
    CHECK(juce::Time::getMillisecondCounter() - t0 < 2'000);
}

// The plugin's own check (Licensing::tick) doesn't make the View busy, so code that waits for
// the licence to settle also waits on ticking(): on Windows a refused connection takes two
// seconds, and a script once read Licensed while an offline check was still on its way to
// GracePeriod.
TEST_CASE("controller: ticking() holds while its own check waits on the server", "[controller]") {
    Hanging hanging; // declared first: it outlives the controller, which may be waiting on it
    Rig r;
    r.api.addLicense("SERIAL-1", false);
    r.controller->start();
    r.controller->activate("SERIAL-1");
    REQUIRE(waitFor([&] { return r.state() == LicenseState::Licensed; }));
    CHECK(waitFor([&] { return !r.controller->ticking(); }));
    r.controller.reset();
    // Two days on, the answer is stale: the next launch's first check asks a server that
    // never answers.
    r.server.advance(2 * 86'400);
    r.machine.advance(2 * 86'400);
    r.controller = std::make_unique<LicenseController>([&] {
        auto b = std::make_unique<FakeBackend>(r.api, r.machine, hanging, r.file);
        b->onCancel = [&] { hanging.cancelled.signal(); };
        return b;
    });
    r.controller->start();
    REQUIRE(waitFor([&] { return hanging.sent.load() == 1; }));
    juce::MessageManager::getInstance()->runDispatchLoopUntil(50);
    CHECK(r.controller->ticking());
    CHECK_FALSE(r.controller->view().busy);
    r.controller.reset();
}

// A View the worker posted before a command was asked for arrives after it: it must not clear
// that command's busy. Seen on a loaded Windows VM, where "offline activation through files"
// read the previous command's outcome as the new one's.
TEST_CASE("controller: a View posted before a command does not clear its busy", "[controller]") {
    Hanging hanging;
    Rig r(&hanging);
    r.onBackend = [&](FakeBackend& b) { b.onCancel = [&] { hanging.cancelled.signal(); }; };
    r.controller->start();
    REQUIRE(waitFor([&] { return r.state() == LicenseState::Unlicensed; }));
    r.controller->checkNow(); // no licence: answered at once, without the network
    // Not pumping the message loop: the worker runs the check and posts its View, unread.
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    r.controller->activate("SERIAL-1"); // hangs on the network
    REQUIRE(waitFor([&] { return hanging.sent.load() == 1; }));
    juce::MessageManager::getInstance()->runDispatchLoopUntil(100); // the check's View lands
    CHECK(r.controller->view().last.code == afterglow::outcome::kNoLicense);
    CHECK(r.controller->view().busy); // the activation is still running
    r.controller.reset();
}

TEST_CASE("controller: a View posted after the controller is gone is dropped", "[controller]") {
    Rig r;
    r.controller->start();
    r.controller.reset(); // its worker may have posted a View; none must reach a dead object
    juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
    SUCCEED();
}

TEST_CASE("controller: offline activation through files", "[controller]") {
    Rig r;
    r.api.addLicense("SERIAL-1");
    r.controller->start();
    REQUIRE(waitFor([&] { return r.state() == LicenseState::Unlicensed; }));
    const juce::TemporaryFile request(".txt"), license(".agl");
    r.controller->saveOfflineRequest(request.getFile());
    REQUIRE(waitFor([&] { return !r.controller->view().busy; }));
    CHECK(r.controller->view().last.code == LicenseController::kRequestSaved);
    const auto text = request.getFile().loadFileAsString().toStdString();
    REQUIRE(afterglow::parseDeviceRequest(text));
    REQUIRE(
        license.getFile().replaceWithText(r.api.offlineLicenseFile("SERIAL-1", text, 30 * 86'400)));
    r.controller->importLicenseFile(juce::File("/no/such/file.agl"));
    r.controller->importLicenseFile(license.getFile());
    REQUIRE(
        waitFor([&] { return !r.controller->view().busy && r.state() == LicenseState::Licensed; }));
    CHECK(r.controller->view().claims->offline);
    r.controller->saveOfflineRequest(juce::File("/no/such/folder/request.txt"));
    REQUIRE(waitFor([&] { return !r.controller->view().busy; }));
    CHECK(r.controller->view().last.code == LicenseController::kRequestNotWritten);
}

TEST_CASE("this computer: its name and OS, as JUCE sees them", "[device]") {
    const afterglow::DeviceDetails d = afterglow::juce_adapter::thisComputer();
    CHECK_FALSE(d.os.empty());
    CHECK(d.os == juce::SystemStats::getOperatingSystemName().toStdString());
    CHECK_FALSE(d.name.empty());
#if !JUCE_MAC // a Mac names itself as its owner set it, in Sharing
    CHECK(d.name == afterglow::juce_adapter::shortComputerName(
                        juce::SystemStats::getComputerName().toStdString()));
#endif
    CHECK(d.name.find(".lan") == std::string::npos);
#if !JUCE_MODULE_AVAILABLE_juce_audio_processors
    CHECK(d.host.empty()); // the tests are no plugin: no host, no format
    CHECK(d.format.empty());
#endif
}

TEST_CASE("a host name loses its domain; a name its owner typed stays whole", "[device]") {
    using afterglow::juce_adapter::shortComputerName;
    CHECK(shortComputerName("MacBookPro.lan") == "MacBookPro");
    CHECK(shortComputerName("studio.example.com") == "studio");
    CHECK(shortComputerName("DESKTOP-4F2K") == "DESKTOP-4F2K");
    CHECK(shortComputerName("Ana's Mac 2.0") == "Ana's Mac 2.0");
    CHECK(shortComputerName(".hidden") == ".hidden");
    CHECK(shortComputerName("") == "");
}

// An update offer belongs to the licence it was checked for: removing that licence takes the
// offer away, and another licence is asked about afresh.
TEST_CASE("controller: an update offer goes with its licence", "[controller]") {
    Rig r;
    r.api.addLicense("SERIAL-1");
    r.api.updatesBody =
        R"({"code":"RELEASE_NOT_COVERED","update":null,"newest":{"version":"2.0.0"},)"
        R"("download_url":"https://p.example/downloads?license=a"})";
    r.controller->start();
    r.controller->activate("SERIAL-1");
    REQUIRE(waitFor([&] { return r.controller->view().update.has_value(); }));
    const int asked = r.api.calls("/updates");
    r.controller->deactivate();
    REQUIRE(waitFor(
        [&] { return r.state() == LicenseState::Unlicensed && !r.controller->view().busy; }));
    REQUIRE(waitFor([&] { return !r.controller->view().update.has_value(); }));
    r.controller->activate("SERIAL-1");
    REQUIRE(waitFor([&] { return r.controller->view().update.has_value(); }));
    CHECK(r.api.calls("/updates") == asked + 1); // asked again, not shown from memory
}

namespace {
/// The channel the last update check asked about: "" for stable.
std::string lastChannel(const FakeApi& api) {
    const auto received = api.received(); // the worker may be sending
    for (auto it = received.rbegin(); it != received.rend(); ++it) {
        if (it->path.find("/updates") != std::string::npos) {
            return it->body.find(R"("channel":"beta")") != std::string::npos ? "beta" : "";
        }
    }
    return "none";
}
} // namespace

// Beta updates are the customer's opt-in, remembered for this computer: opting in asks the beta
// channel at once; a stored opt-in is used from the first check; a setting that can't be saved
// changes nothing.
TEST_CASE("controller: beta updates are an opt-in", "[controller]") {
    Rig r;
    r.api.addLicense("SERIAL-1");
    r.controller->start();
    r.controller->activate("SERIAL-1");
    REQUIRE(waitFor([&] { return r.controller->view().update.has_value(); }));
    CHECK(lastChannel(r.api) == "");
    CHECK_FALSE(r.controller->view().betaUpdates);
    const int asked = r.api.calls("/updates");
    r.controller->setBetaUpdates(true);
    REQUIRE(waitFor([&] { return r.api.calls("/updates") == asked + 1; }));
    CHECK(lastChannel(r.api) == "beta");
    REQUIRE(
        waitFor([&] { return r.controller->view().betaUpdates && !r.controller->view().busy; }));
    CHECK(r.backend.load()->beta);

    r.backend.load()->saves = false;
    r.controller->setBetaUpdates(false);
    REQUIRE(waitFor(
        [&] { return r.controller->view().last.code == LicenseController::kPreferenceNotSaved; }));
    CHECK(r.controller->view().betaUpdates); // still on: nothing changed
}

TEST_CASE("controller: a remembered beta opt-in is used from the first check", "[controller]") {
    Rig r;
    r.onBackend = [](FakeBackend& b) { b.beta = true; };
    r.api.addLicense("SERIAL-1");
    r.controller->start();
    r.controller->activate("SERIAL-1");
    REQUIRE(waitFor([&] { return r.controller->view().update.has_value(); }));
    CHECK(lastChannel(r.api) == "beta");
    CHECK(r.controller->view().betaUpdates);
}

// The helpers a plugin asks about features and its own build (coverage.hpp), on the licence in
// hand: answers only, never a change to the audio.
TEST_CASE("controller: the view says what the licence unlocks", "[controller]") {
    Rig r;
    auto& licence = r.api.addLicense("SERIAL-1");
    licence.ent = "export.mp3 stems";
    licence.updatesUntil = kNow - 86'400;
    licence.maxMajor = 2;
    r.controller->start();
    REQUIRE(waitFor([&] { return r.state() == LicenseState::Unlicensed; }));
    CHECK_FALSE(r.controller->view().hasEntitlement("stems")); // no licence yet
    CHECK(r.controller->view().coversBuild("9.0.0", kNow));    // nothing limits it
    r.controller->activate("SERIAL-1");
    REQUIRE(waitFor([&] { return r.state() == LicenseState::Licensed; }));
    const auto v = r.controller->view();
    CHECK(v.hasEntitlement("stems"));
    CHECK_FALSE(v.hasEntitlement("surround"));
    CHECK(v.coversBuild("2.4.1", kNow - 86'400));
    CHECK_FALSE(v.coversBuild("2.4.1", kNow)); // released after its updates ended
    CHECK_FALSE(v.coversBuild("3.0.0", kNow - 86'400));
    CHECK(afterglow::sessionAudioEnabled(afterglow::startSession(r.controller->published())));
}

// An add-on paid by the month stops at its own end while the plugin runs, offline too: the
// worker publishes a new View by itself.
TEST_CASE("controller: an add-on with an end stops at it", "[controller]") {
    Rig r;
    auto& licence = r.api.addLicense("SERIAL-1");
    licence.ent = "export.mp3 stems";
    licence.entUntil = "stems=" + std::to_string(kNow + 3'600);
    r.controller->start();
    REQUIRE(waitFor([&] { return r.state() == LicenseState::Unlicensed; }));
    r.controller->activate("SERIAL-1");
    REQUIRE(waitFor([&] { return r.state() == LicenseState::Licensed; }));
    CHECK(r.controller->view().hasEntitlement("stems"));
    r.machine.advance(3'600);
    r.server.advance(3'600);
    r.controller->checkNow();
    REQUIRE(waitFor([&] { return !r.controller->view().hasEntitlement("stems"); }));
    CHECK(r.controller->view().hasEntitlement("export.mp3"));
    CHECK(r.state() == LicenseState::Licensed);
}

// A token can stay in hand after the licence stops letting the plugin play (offline past its
// grace, the clock set back): it unlocks nothing then.
TEST_CASE("controller: entitlements follow the licence state, not only the token", "[controller]") {
    afterglow::juce_adapter::View v;
    afterglow::Claims claims;
    claims.valid = true;
    claims.ent = "stems";
    v.claims = claims;
    for (const auto state : {LicenseState::Licensed, LicenseState::Trial, LicenseState::GracePeriod,
                             LicenseState::FloatingLeased}) {
        v.snapshot.state = state;
        CHECK(v.hasEntitlement("stems"));
    }
    for (const auto state : {LicenseState::Expired, LicenseState::Revoked, LicenseState::Unlicensed,
                             LicenseState::FloatingLeaseLost, LicenseState::Loading}) {
        v.snapshot.state = state;
        CHECK_FALSE(v.hasEntitlement("stems"));
    }
}

// "Licensed to": the owner the seller gave, from the signed token, so a relaunch without a
// connection still says it; a licence nobody owns says nothing.
TEST_CASE("controller: the view says whom the licence is for", "[controller]") {
    Rig r;
    r.api.addLicense("SERIAL-1").ownerClaims =
        R"(,"customer_name":"Zo%C3%AB O'Brien %26 Co","customer_email":"zoe@example.com")";
    r.api.addLicense("SERIAL-2");
    r.controller->start();
    REQUIRE(waitFor([&] { return r.state() == LicenseState::Unlicensed; }));
    CHECK_FALSE(r.controller->licensedTo()); // no licence yet
    r.controller->activate("SERIAL-1");
    REQUIRE(waitFor([&] { return r.state() == LicenseState::Licensed; }));
    const auto holder = r.controller->licensedTo();
    REQUIRE(holder);
    CHECK(holder->name == juce::String::fromUTF8("Zo\xC3\xAB O'Brien & Co"));
    CHECK(holder->email == "zoe@example.com");
    CHECK(holder->toString() ==
          juce::String::fromUTF8("Zo\xC3\xAB O'Brien & Co (zoe@example.com)"));
    r.controller.reset(); // the host closes; it opens again without a connection
    r.api.down = true;
    r.controller = std::make_unique<LicenseController>(
        [&r] { return std::make_unique<FakeBackend>(r.api, r.machine, r.api, r.file); });
    r.controller->start();
    REQUIRE(waitFor([&] { return r.state() == LicenseState::Licensed; }));
    REQUIRE(r.controller->licensedTo());
    CHECK(r.controller->licensedTo()->email == "zoe@example.com");
    r.api.down = false;
    r.controller->deactivate();
    REQUIRE(waitFor([&] { return r.state() == LicenseState::Unlicensed; }));
    CHECK_FALSE(r.controller->licensedTo());
    r.controller->activate("SERIAL-2"); // nobody owns it
    REQUIRE(waitFor([&] { return r.state() == LicenseState::Licensed; }));
    CHECK_FALSE(r.controller->licensedTo());
}

// Only while the licence is in use, and either half alone reads on its own.
TEST_CASE("controller: the holder follows the licence state", "[controller]") {
    afterglow::juce_adapter::View v;
    afterglow::Claims claims;
    claims.valid = true;
    claims.customerEmail = "zoe@example.com";
    v.claims = claims;
    v.snapshot.state = LicenseState::Licensed;
    REQUIRE(v.licensedTo());
    CHECK(v.licensedTo()->toString() == "zoe@example.com");
    v.claims->customerName = "Zoe";
    v.claims->customerEmail.clear();
    CHECK(v.licensedTo()->toString() == "Zoe");
    for (const auto state : {LicenseState::Expired, LicenseState::Revoked, LicenseState::Unlicensed,
                             LicenseState::FloatingLeaseLost, LicenseState::Loading}) {
        v.snapshot.state = state;
        CHECK_FALSE(v.licensedTo());
    }
    v.snapshot.state = LicenseState::Licensed;
    v.claims->valid = false;
    CHECK_FALSE(v.licensedTo());
    // A trial is nobody's licence, whatever its token carries (the trial's email, say).
    v.claims->valid = true;
    v.claims->trial = true;
    v.snapshot.state = LicenseState::Trial;
    CHECK_FALSE(v.licensedTo());
}

// A subscription's licence: what it paid for, then owned for good (the token's claims).
TEST_CASE("controller: the view says what a subscription paid for", "[controller]") {
    Rig r;
    auto& licence = r.api.addLicense("SERIAL-1");
    licence.subscription = true;
    licence.paidThrough = kNow + 30 * 86'400;
    r.controller->start();
    REQUIRE(waitFor([&] { return r.state() == LicenseState::Unlicensed; }));
    CHECK_FALSE(r.controller->view().isSubscription()); // no licence yet
    r.controller->activate("SERIAL-1");
    REQUIRE(waitFor([&] { return r.state() == LicenseState::Licensed; }));
    CHECK(r.controller->view().isSubscription());
    CHECK(r.controller->view().paidThroughUnix() == licence.paidThrough);
    CHECK_FALSE(r.controller->view().ownedOutright());
    licence.owned = true;
    r.controller->checkNow();
    REQUIRE(waitFor([&] { return r.controller->view().ownedOutright(); }));
    CHECK(r.controller->view().isSubscription());
    CHECK(r.controller->view().paidThroughUnix() == 0);
}

// The screens' words for a subscription: paid until, payment due, owned, lapsed.
TEST_CASE("messages: a subscription's details and headline", "[controller]") {
    using afterglow::juce_adapter::detailsLine;
    using afterglow::juce_adapter::headline;
    using afterglow::juce_adapter::nextScreenChange;
    afterglow::juce_adapter::View v;
    v.snapshot.state = LicenseState::Licensed;
    afterglow::Claims c;
    c.valid = true;
    c.subscription = true;
    c.paidThrough = kNow + 86'400;
    c.exp = kNow + 8 * 86'400;
    v.claims = c;
    CHECK(detailsLine(v, kNow).startsWith("Subscription paid until "));
    CHECK(nextScreenChange(v, kNow) == c.paidThrough); // then it says the payment is due
    // In the grace, the date is the licence's end (grace_until), not the token's exp: with a
    // grace longer than the offline grace, exp is sooner and moves on at every check.
    CHECK(detailsLine(v, kNow + 2 * 86'400)
              .startsWith("Subscription payment due: renew to keep using it."));
    v.claims->graceUntil = kNow + 31 * 86'400;
    const auto due = detailsLine(v, kNow + 2 * 86'400);
    CHECK(due.startsWith("Subscription payment due: works until " +
                         juce::Time(v.claims->graceUntil * 1000).toString(true, false) + "."));
    CHECK_FALSE(due.contains(juce::Time(c.exp * 1000).toString(true, false)));
    v.snapshot.state = LicenseState::FloatingLeased; // a shared seat says it too
    CHECK(detailsLine(v, kNow + 2 * 86'400).startsWith("Subscription payment due: works until "));
    CHECK(nextScreenChange(v, kNow) == c.paidThrough);
    v.snapshot.state = LicenseState::Licensed;
    v.claims->paidThrough = 0;
    v.claims->owned = true;
    CHECK(detailsLine(v, kNow).startsWith("Yours for good"));
    v.snapshot.state = LicenseState::Expired;
    v.claims->owned = false;
    CHECK(headline(v, kNow) == "Your subscription has lapsed");
    v.claims->subscription = false;
    CHECK(headline(v, kNow) == "Your licence has expired");
}
