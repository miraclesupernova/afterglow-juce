// LicenseController::openContent: from the first read of the licence file, on any thread, and
// for the plugin's whole life once a licence brought the keys.
#include "juce_harness.hpp"

#include <catch2/catch_test_macros.hpp>
#include <future>
#include <thread>

using afterglow::ContentKey;
using afterglow::LicenseState;
using afterglow::juce_adapter::LicenseController;
using Status = afterglow::OpenedContent::Status;
using namespace afterglow::test;

namespace {

ContentKey filled(std::uint8_t with) {
    ContentKey key{};
    key.fill(with);
    return key;
}

struct Rig {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    std::shared_ptr<SharedFile> file = std::make_shared<SharedFile>();
    const std::string sealed = sealedContent(filled(0xA1), "wavetable");

    Rig() {
        api.contentKeys = {filled(0xA1)};
        api.addLicense("SERIAL-1");
    }
    std::unique_ptr<LicenseController> plugin(std::function<void()> first = {}) {
        return std::make_unique<LicenseController>([this, first] {
            if (first) {
                first();
            }
            return std::make_unique<FakeBackend>(api, machine, api, file);
        });
    }
    Status open(const LicenseController& c) const {
        return c.openContent(sealed.data(), sealed.size()).status;
    }
    void activate(LicenseController& c) const {
        c.start();
        c.activate("SERIAL-1");
        // The View comes after the state, on the message thread, and names the licence.
        REQUIRE(waitFor([&] {
            return c.published().state == LicenseState::Licensed && !c.view().licenseId.empty();
        }));
    }
};

} // namespace

TEST_CASE("content: locked until a licence, then open through a refusal", "[controller]") {
    Rig r;
    auto c = r.plugin();
    CHECK(r.open(*c) == Status::Locked); // before start(): at once, with no licence read
    r.activate(*c);
    const auto got = c->openContent(r.sealed.data(), r.sealed.size());
    REQUIRE(got);
    CHECK(std::string(got.bytes.begin(), got.bytes.end()) == "wavetable");

    // Revoked while it plays: this run keeps its content, the next one has none.
    r.api.license(c->view().licenseId).code = "REVOKED";
    c->checkNow();
    REQUIRE(waitFor([&] { return c->published().state == LicenseState::Revoked; }));
    CHECK(r.open(*c) == Status::Opened);
    c.reset();
    c = r.plugin();
    c->start();
    CHECK(r.open(*c) == Status::Locked);
}

TEST_CASE("content: a new key joins those a session has", "[controller]") {
    Rig r;
    auto c = r.plugin();
    r.activate(*c);
    r.api.contentKeys = {filled(0xB2)}; // the old one withdrawn, a new one made
    const auto fresh = sealedContent(filled(0xB2), "x");
    c->checkNow();
    REQUIRE(waitFor(
        [&] { return c->openContent(fresh.data(), fresh.size()).status == Status::Opened; }));
    CHECK(r.open(*c) == Status::Opened);
}

// The seller made a key and shipped the build that needs it just after this plugin's daily check:
// opening the content asks for it, and the content opens within the hour.
TEST_CASE("content: a key the licence hasn't brought is asked for", "[controller]") {
    Rig r;
    auto c = r.plugin();
    r.activate(*c);
    r.api.contentKeys = {filled(0xB2), filled(0xA1)};
    const auto fresh = sealedContent(filled(0xB2), "x");
    const auto tries = [&] { return c->openContent(fresh.data(), fresh.size()).status; };
    r.server.advance(3'700); // since its last check; the next is due in most of a day
    r.machine.advance(3'700);
    CHECK(tries() == Status::NoKey);
    REQUIRE(waitFor([&] { return tries() == Status::Opened; }));
}

// A host renders right after it loads: the first call waits for the licence file, on whichever
// thread asks, and needs no network.
TEST_CASE("content: the first call waits for the licence file", "[controller]") {
    Rig r;
    {
        auto c = r.plugin();
        r.activate(*c);
    }
    r.api.down = true;
    auto c = r.plugin([] { std::this_thread::sleep_for(std::chrono::milliseconds(100)); });
    c->start();
    auto status = std::async(std::launch::async, [&] { return r.open(*c); });
    CHECK(status.get() == Status::Opened);
}

TEST_CASE("content: a licence file that never answers holds nobody for long", "[controller]") {
    Rig r;
    juce::WaitableEvent go;
    auto c = r.plugin([&go] { go.wait(20'000); });
    c->start();
    const auto from = juce::Time::getMillisecondCounter();
    CHECK(r.open(*c) == Status::Locked);
    const auto waited = juce::Time::getMillisecondCounter() - from;
    CHECK(waited >= 900);
    CHECK(waited < 5'000);
    go.signal();
}
