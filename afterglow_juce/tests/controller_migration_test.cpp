// The start's migration of what an earlier version left on the computer: asked
// once per computer, settled by a definite answer or by any licence held here, and never
// while a licence is in hand.
#include "juce_harness.hpp"

#include <catch2/catch_test_macros.hpp>

using afterglow::LicenseState;
using afterglow::juce_adapter::Action;
using afterglow::juce_adapter::LegacyLicense;
using afterglow::juce_adapter::LicenseController;
using namespace afterglow::test;

namespace {
constexpr std::int64_t kNow = 1'795'780'800;
const std::string kOldFile("\xef\xbb\xbf"
                           "OLD LICENCE\r\nkey=OLD-0001\r\n");

juce::MemoryBlock bytes(const std::string& s) {
    return {s.data(), s.size()};
}

/// One computer: the licence file and the migration marker outlive each start.
struct Computer {
    FakeClock server{kNow};
    FakeClock machine{kNow};
    FakeApi api{server};
    std::shared_ptr<SharedFile> file = std::make_shared<SharedFile>();
    bool settled = false; ///< The marker, kept across starts.
    std::function<LegacyLicense()> found = [] { return LegacyLicense::file(bytes(kOldFile)); };
    int asked = 0; ///< How often the hook ran, over every start.

    /// Starts the plugin, runs until its first answers are on screen, and closes it.
    afterglow::juce_adapter::View start() {
        FakeBackend* made = nullptr;
        std::atomic<bool> looked{false};
        auto controller = std::make_unique<LicenseController>([&] {
            auto b = std::make_unique<FakeBackend>(api, machine, api, file);
            b->settled = settled;
            b->legacy = found;
            b->onLook = [&looked] { looked = true; }; // from tick(): the start is over
            made = b.get();
            return b;
        });
        controller->start();
        REQUIRE(waitFor([&] {
            const auto& v = controller->view();
            return looked && v.snapshot.state != LicenseState::Loading && !v.busy;
        }));
        juce::MessageManager::getInstance()->runDispatchLoopUntil(100); // any later View lands
        const auto view = controller->view();
        settled = made->settled;
        asked += made->legacyAsked;
        controller.reset();
        return view;
    }
};
} // namespace

TEST_CASE("migration: an earlier version's file licenses the first start, once",
          "[controller][migration]") {
    Computer c;
    c.api.addLicense("OLD-0001");
    c.api.legacyFiles[kOldFile] = "OLD-0001";
    auto v = c.start();
    CHECK(v.snapshot.state == LicenseState::Licensed);
    CHECK(v.lastAction == Action::Migrate);
    CHECK(afterglow::juce_adapter::resultMessage(v) ==
          "Your licence from the earlier version was carried over.");
    CHECK(c.api.lastLegacyFile == kOldFile);
    CHECK(c.settled);
    // Deactivated later: the licence file goes, the marker stays, so the old file isn't sent.
    c.file->blob.reset();
    v = c.start();
    CHECK(v.snapshot.state == LicenseState::Unlicensed);
    CHECK(c.api.calls("/migrations") == 1);
    CHECK(c.asked == 1);
}

TEST_CASE("migration: a key the earlier version kept is an activation", "[controller][migration]") {
    Computer c;
    c.api.addLicense("OLD-0001");
    c.found = [] { return LegacyLicense::key(" OLD-0001 "); };
    const auto v = c.start();
    CHECK(v.snapshot.state == LicenseState::Licensed);
    CHECK(c.api.calls("/activations") == 1);
    CHECK(c.api.calls("/migrations") == 0);
    CHECK(c.settled);
}

TEST_CASE("migration: a no settles it quietly; no answer asks again next start",
          "[controller][migration]") {
    Computer c;
    c.api.down = true;
    auto v = c.start();
    CHECK(v.snapshot.state == LicenseState::Unlicensed);
    CHECK_FALSE(c.settled); // offline: the next start tries again
    c.api.down = false;
    v = c.start(); // the seller's server doesn't know the file
    CHECK(v.snapshot.state == LicenseState::Unlicensed);
    CHECK(afterglow::juce_adapter::resultMessage(v).isEmpty()); // as on any first start
    CHECK(c.settled);
    c.start();
    CHECK(c.api.calls("/migrations") == 2);
    CHECK(c.asked == 2);
}

TEST_CASE("migration: nothing found asks again next start, and sends nothing",
          "[controller][migration]") {
    Computer c;
    c.found = [] { return LegacyLicense::none(); };
    c.start();
    c.start();
    CHECK(c.asked == 2);
    CHECK_FALSE(c.settled);
    CHECK(c.api.requests().empty());
}

TEST_CASE("migration: a licence or trial held here settles it, and the hook never runs",
          "[controller][migration]") {
    Computer c;
    c.api.addLicense("SERIAL-1");
    c.found = [] { return LegacyLicense::none(); };
    c.start(); // nothing found
    {
        FakeBackend* made = nullptr;
        LicenseController controller([&] {
            auto b = std::make_unique<FakeBackend>(c.api, c.machine, c.api, c.file);
            b->settled = false;
            made = b.get();
            return b;
        });
        controller.start();
        REQUIRE(
            waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
        controller.activate("SERIAL-1"); // the customer types their serial instead
        REQUIRE(
            waitFor([&] { return controller.view().snapshot.state == LicenseState::Licensed; }));
        REQUIRE(waitFor([&] { return made->settled.load(); }));
        c.settled = true;
    }
    c.found = [] { return LegacyLicense::file(bytes(kOldFile)); };
    c.file->blob.reset(); // deactivated later
    c.start();
    CHECK(c.api.calls("/migrations") == 0);
}

TEST_CASE("migration: a licence file in hand at the start is never replaced",
          "[controller][migration]") {
    Computer c;
    c.api.addLicense("SERIAL-1");
    c.api.legacyFiles[kOldFile] = "SERIAL-1";
    c.settled = true;
    c.found = [] { return LegacyLicense::none(); };
    c.start();
    {
        LicenseController controller(
            [&] { return std::make_unique<FakeBackend>(c.api, c.machine, c.api, c.file); });
        controller.start();
        controller.activate("SERIAL-1");
        REQUIRE(
            waitFor([&] { return controller.view().snapshot.state == LicenseState::Licensed; }));
    }
    c.settled = false; // a marker lost, with the licence file still there
    c.found = [] { return LegacyLicense::file(bytes(kOldFile)); };
    const auto v = c.start();
    CHECK(v.snapshot.state == LicenseState::Licensed);
    CHECK(c.api.calls("/migrations") == 0);
    CHECK(c.asked == 0); // settled at the first start; a licence in hand at the last
    CHECK(c.settled);
}

TEST_CASE("migration: the screen says it is looking while it sends", "[controller][migration]") {
    afterglow::juce_adapter::View v;
    v.migrating = true;
    CHECK(afterglow::juce_adapter::headline(v, kNow) == "Looking for an earlier licence...");
}
