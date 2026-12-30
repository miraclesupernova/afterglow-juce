// The update's installer downloaded from the plugin's screen: checked into the folder, never
// over a file already there, refused when it isn't the published bytes, cancelled without a
// trace, skipped for good; and a plugin closed mid-download waits for it and leaves nothing.
#include "juce_harness.hpp"
#include "screen_probe.hpp"

#include <afterglow/sha256.hpp>
#include <catch2/catch_test_macros.hpp>
#include <mutex>
#include <thread>

using afterglow::LicenseState;
using afterglow::juce_adapter::ActivationComponent;
using afterglow::juce_adapter::DownloadView;
using afterglow::juce_adapter::LicenseController;
using afterglow::juce_adapter::detail::UpdateDownload;
using namespace afterglow::test;
using Phase = DownloadView::Phase;

namespace {

const std::string kArtifact = "art_01jdq8m5x3t0b6s8m4w2c9v7rb";
const std::string kUrl = "https://cdn.example/meridian-140.pkg?sig=1";

std::string sha(const std::string& bytes) {
    afterglow::Sha256 h;
    h.update(bytes);
    return h.finishHex();
}

/// What the fake CDN serves, shared with the test.
struct Cdn {
    std::string body = std::string(250'000, 'm');
    int status = 200;
    std::atomic<bool> hold{false};      ///< After the first piece, wait until cancelled.
    std::atomic<bool> cancelled{false}; ///< The fetch was cancelled, and not reset since.
    std::atomic<int> fetches{0};
    std::mutex m;
    std::string lastUrl;
};

class CdnFetch final : public afterglow::juce_adapter::InstallerFetch {
  public:
    explicit CdnFetch(std::shared_ptr<Cdn> cdn) : cdn_(std::move(cdn)) {}
    int fetch(const std::string& url,
              const afterglow::juce_adapter::JuceTransport::Sink& sink) override {
        ++cdn_->fetches;
        {
            const std::lock_guard<std::mutex> lock(cdn_->m);
            cdn_->lastUrl = url;
        }
        const auto* bytes = reinterpret_cast<const std::uint8_t*>(cdn_->body.data());
        for (std::size_t at = 0; at < cdn_->body.size(); at += 10'000) {
            if (cdn_->cancelled) {
                return 0;
            }
            if (!sink(bytes + at, std::min<std::size_t>(10'000, cdn_->body.size() - at))) {
                return 0;
            }
            while (cdn_->hold && !cdn_->cancelled) {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
        }
        return cdn_->cancelled ? 0 : cdn_->status;
    }
    void cancel() override { cdn_->cancelled = true; }
    void reset() override { cdn_->cancelled = false; }

  private:
    std::shared_ptr<Cdn> cdn_;
};

/// A licensed plugin offered 1.4.0 with an installer, the fake CDN and a downloads folder.
struct Shop {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    std::shared_ptr<Cdn> cdn = std::make_shared<Cdn>();
    juce::TemporaryFile scratch;
    juce::File folder = scratch.getFile();
    std::string skipped;
    std::string buy; ///< PluginConfig::buyUrl
    std::unique_ptr<LicenseController> controller;
    std::unique_ptr<ActivationComponent> screens;
    std::vector<juce::String> opened;
    std::vector<juce::File> revealed;

    explicit Shop(const std::string& version = "1.4.0", const std::string& published = {}) {
        REQUIRE(folder.createDirectory());
        api.addLicense("SERIAL-1");
        const std::string hash = sha(published.empty() ? cdn->body : published);
        const std::string installer =
            R"("installer":{"id":")" + kArtifact + R"(","file_name":"Meridian )" + version +
            R"(.pkg","size":)" + std::to_string(cdn->body.size()) + R"(,"sha256":")" + hash + "\"}";
        api.updatesBody =
            R"({"code":"UPDATE_AVAILABLE","update":{"version":")" + version + R"(","notes":"",)" +
            installer +
            R"(},"newest":null,"download_url":"https://portal.example.com/downloads?license=x"})";
        api.linkBody = R"({"url":")" + kUrl +
                       R"(","expires_at":"2026-12-01T13:00:00Z","file_name":"Meridian )" + version +
                       R"(.pkg","size":)" + std::to_string(cdn->body.size()) + R"(,"sha256":")" +
                       hash + "\"}";
    }
    ~Shop() {
        screens.reset();
        controller.reset();
        folder.deleteRecursively();
    }
    void open(int width = 480, int height = 400) {
        controller = std::make_unique<LicenseController>([this] {
            auto b = std::make_unique<FakeBackend>(api, machine, api);
            b->fetch = std::make_unique<CdnFetch>(cdn);
            b->downloads = folder;
            b->skipped = skipped;
            b->buy = buy;
            return b;
        });
        screens = std::make_unique<ActivationComponent>(*controller);
        screens->setPageOpener([this](const juce::String& u) { opened.push_back(u); });
        screens->setFileRevealer([this](const juce::File& f) { revealed.push_back(f); });
        screens->setSize(width, height);
        controller->start();
        REQUIRE(
            waitFor([&] { return controller->view().snapshot.state != LicenseState::Loading; }));
    }
    void licensedWithOffer() {
        open();
        controller->activate("SERIAL-1");
        REQUIRE(waitFor([&] { return controller->view().update.has_value(); }));
        REQUIRE(waitFor([&] { return visibleButtonTexts(*screens).count("Download 1.4.0") == 1; }));
    }
    Phase phase() const { return controller->view().download.phase; }
    juce::Array<juce::File> files() const {
        return folder.findChildFiles(juce::File::findFiles, false, "*");
    }
};

} // namespace

TEST_CASE("download screens: the installer is saved, checked, under its own name", "[download]") {
    Shop shop;
    shop.licensedWithOffer();
    CHECK(visibleButtonTexts(*shop.screens).count("Skip this version") == 1);
    fitsAndSnapshot(*shop.screens, "update-download-offered");
    button(*shop.screens, "Download 1.4.0").onClick();
    REQUIRE(waitFor([&] { return shop.phase() == Phase::Saved; }));
    const juce::File saved = shop.folder.getChildFile("Meridian 1.4.0.pkg");
    CHECK(shop.controller->view().download.file == saved);
    CHECK(saved.loadFileAsString().toStdString() == shop.cdn->body);
    CHECK(shop.files().size() == 1); // no part file left beside it
    {
        const std::lock_guard<std::mutex> lock(shop.cdn->m);
        CHECK(shop.cdn->lastUrl == kUrl);
    }
    CHECK(shop.opened.empty()); // nothing opened in the browser
    // The download has a line of its own: the last action's result stays as it was.
    CHECK(shop.controller->view().lastAction == afterglow::juce_adapter::Action::Activate);
    REQUIRE(waitFor([&] { return visibleButtonTexts(*shop.screens).count("Show file") == 1; }));
    CHECK(shows(*shop.screens, "Version 1.4.0 is in "));
    fitsAndSnapshot(*shop.screens, "update-download-saved");
    shop.screens->setSize(520, 500);
    fitsAndSnapshot(*shop.screens, "update-download-saved-wide");
    button(*shop.screens, "Show file").onClick();
    CHECK(shop.revealed == std::vector<juce::File>{saved});
}

// "Show file" did nothing at all once the customer had moved or deleted the installer.
TEST_CASE("download screens: an installer moved away is offered again", "[download]") {
    Shop shop;
    shop.licensedWithOffer();
    button(*shop.screens, "Download 1.4.0").onClick();
    REQUIRE(waitFor([&] { return visibleButtonTexts(*shop.screens).count("Show file") == 1; }));
    const juce::File saved = shop.controller->view().download.file;
    REQUIRE(saved.deleteFile());
    button(*shop.screens, "Show file").onClick();
    CHECK(shop.revealed.empty());
    CHECK(shows(*shop.screens, "Version 1.4.0 was downloaded, but it's no longer in "));
    CHECK(visibleButtonTexts(*shop.screens).count("Show file") == 0);
    fitsAndSnapshot(*shop.screens, "update-download-gone");
    // Back under the same name before the window saw a download run, as a quick one can be.
    REQUIRE(saved.replaceWithText("the installer"));
    shop.screens->setText(nullptr); // a refresh
    CHECK(visibleButtonTexts(*shop.screens).count("Show file") == 1);
    REQUIRE(saved.deleteFile());
    button(*shop.screens, "Show file").onClick();
    button(*shop.screens, "Download 1.4.0").onClick();
    REQUIRE(waitFor([&] { return visibleButtonTexts(*shop.screens).count("Show file") == 1; }));
    CHECK(shop.controller->view().download.file == saved); // the same name again
    CHECK(shows(*shop.screens, "Version 1.4.0 is in "));
    button(*shop.screens, "Show file").onClick();
    CHECK(shop.revealed == std::vector<juce::File>{saved});
}

TEST_CASE("download screens: a file already there is never replaced", "[download]") {
    Shop shop;
    const juce::File mine = shop.folder.getChildFile("Meridian 1.4.0.pkg");
    REQUIRE(mine.replaceWithText("the customer's own"));
    shop.licensedWithOffer();
    button(*shop.screens, "Download 1.4.0").onClick();
    REQUIRE(waitFor([&] { return shop.phase() == Phase::Saved; }));
    CHECK(shop.controller->view().download.file ==
          shop.folder.getChildFile("Meridian 1.4.0 (2).pkg"));
    CHECK(mine.loadFileAsString() == "the customer's own");
}

TEST_CASE("download screens: bytes that aren't the installer are removed", "[download]") {
    Shop shop("1.4.0", "the bytes the merchant published");
    shop.licensedWithOffer();
    button(*shop.screens, "Download 1.4.0").onClick();
    REQUIRE(waitFor([&] { return shop.phase() == Phase::Failed; }));
    CHECK(shop.controller->view().download.failure == UpdateDownload::kCorrupt);
    CHECK(shop.files().isEmpty());
    REQUIRE(waitFor(
        [&] { return visibleButtonTexts(*shop.screens).count("Open download page") == 1; }));
    CHECK(shows(*shop.screens, "Version 1.4.0 didn't download."));
    CHECK(visibleButtonTexts(*shop.screens).count("Download 1.4.0") == 1); // try again
    fitsAndSnapshot(*shop.screens, "update-download-failed");
    button(*shop.screens, "Open download page").onClick();
    CHECK(shop.opened ==
          std::vector<juce::String>{"https://portal.example.com/downloads?license=x"});
}

TEST_CASE("download screens: an interrupted fetch or a refused link fails, the page remains",
          "[download]") {
    Shop shop;
    shop.cdn->status = 403; // the link ran out
    shop.licensedWithOffer();
    button(*shop.screens, "Download 1.4.0").onClick();
    REQUIRE(waitFor([&] { return shop.phase() == Phase::Failed; }));
    CHECK(shop.controller->view().download.failure == UpdateDownload::kInterrupted);
    CHECK(shop.files().isEmpty());
    // The seller removed this computer: the server refuses the link, and says why.
    shop.api.removeSeat(shop.controller->view().licenseId,
                        shop.controller->view().diagnostics.device.deviceId);
    REQUIRE(
        waitFor([&] { return visibleButtonTexts(*shop.screens).count("Download 1.4.0") == 1; }));
    button(*shop.screens, "Download 1.4.0").onClick();
    REQUIRE(waitFor([&] {
        return shop.phase() == Phase::Failed &&
               shop.controller->view().download.failure == "NO_SEAT";
    }));
    CHECK(shop.cdn->fetches == 1); // no link, no fetch
}

TEST_CASE("download screens: cancel ends it and leaves nothing", "[download]") {
    Shop shop;
    shop.cdn->hold = true;
    shop.licensedWithOffer();
    button(*shop.screens, "Download 1.4.0").onClick();
    REQUIRE(waitFor([&] { return shop.controller->view().download.received > 0; }));
    REQUIRE(waitFor([&] { return visibleButtonTexts(*shop.screens).count("Cancel") == 1; }));
    // The screen draws the received bytes on its next refresh, not with them.
    CHECK(waitFor([&] { return shows(*shop.screens, "Downloading version 1.4.0: 4%"); }));
    CHECK(visibleButtonTexts(*shop.screens).count("Skip this version") == 0);
    fitsAndSnapshot(*shop.screens, "update-downloading");
    button(*shop.screens, "Cancel").onClick();
    REQUIRE(waitFor([&] { return shop.phase() == Phase::Idle; }));
    REQUIRE(waitFor([&] { return shop.files().isEmpty(); }));
    REQUIRE(
        waitFor([&] { return visibleButtonTexts(*shop.screens).count("Download 1.4.0") == 1; }));
    // And again, to the end.
    shop.cdn->hold = false;
    button(*shop.screens, "Download 1.4.0").onClick();
    REQUIRE(waitFor([&] { return shop.phase() == Phase::Saved; }));
    CHECK(shop.files().size() == 1);
}

TEST_CASE("download screens: closing the plugin mid-download waits and leaves nothing",
          "[download]") {
    Shop shop;
    shop.cdn->hold = true;
    shop.licensedWithOffer();
    button(*shop.screens, "Download 1.4.0").onClick();
    REQUIRE(waitFor([&] { return shop.phase() == Phase::Downloading; }));
    REQUIRE(waitFor([&] { return shop.controller->view().download.received > 0; }));
    const auto t0 = juce::Time::getMillisecondCounter();
    shop.screens.reset();
    shop.controller.reset();
    CHECK(juce::Time::getMillisecondCounter() - t0 < 3'000);
    CHECK(shop.files().isEmpty());
}

TEST_CASE("download screens: a folder that refuses the file says so", "[download]") {
    Shop shop;
    shop.folder.deleteRecursively();
    REQUIRE(shop.folder.replaceWithText("a file where the folder should be"));
    shop.licensedWithOffer();
    button(*shop.screens, "Download 1.4.0").onClick();
    REQUIRE(waitFor([&] { return shop.phase() == Phase::Failed; }));
    CHECK(shop.controller->view().download.failure == UpdateDownload::kNotSaved);
    REQUIRE(waitFor(
        [&] { return visibleButtonTexts(*shop.screens).count("Open download page") == 1; }));
    CHECK(shows(*shop.screens, "Version 1.4.0 couldn't be saved in "));
    shop.folder.deleteFile();
}

TEST_CASE("download screens: a skipped version isn't offered again; a newer one is", "[download]") {
    {
        Shop shop;
        shop.licensedWithOffer();
        button(*shop.screens, "Skip this version").onClick();
        REQUIRE(waitFor([&] { return shop.controller->view().skippedVersion == "1.4.0"; }));
        REQUIRE(waitFor(
            [&] { return visibleButtonTexts(*shop.screens).count("Download 1.4.0") == 0; }));
        CHECK(shows(*shop.screens, "Version 1.4.0 won't be offered again on this computer."));
        CHECK_FALSE(shows(*shop.screens, "Version 1.4.0 is available."));
    }
    {
        Shop shop; // another start: the skip was kept beside the licence file
        shop.skipped = "1.4.0";
        shop.open();
        shop.controller->activate("SERIAL-1");
        REQUIRE(waitFor([&] { return shop.controller->view().update.has_value(); }));
        waitFor([] { return false; }, 100);
        CHECK(visibleButtonTexts(*shop.screens).count("Download 1.4.0") == 0);
    }
    {
        Shop shop("1.5.0");
        shop.skipped = "1.4.0";
        shop.open();
        shop.controller->activate("SERIAL-1");
        REQUIRE(waitFor(
            [&] { return visibleButtonTexts(*shop.screens).count("Download 1.5.0") == 1; }));
    }
}

TEST_CASE("download screens: a download under way stays on screen, cancellable, whatever the "
          "offer or licence does",
          "[download]") {
    Shop shop;
    shop.cdn->hold = true;
    shop.licensedWithOffer();
    button(*shop.screens, "Download 1.4.0").onClick();
    REQUIRE(waitFor([&] { return shop.controller->view().download.received > 0; }));
    // A newer release comes out mid-download (a check asks again at once on a channel change).
    const auto at = shop.api.updatesBody.find("\"1.4.0\"");
    REQUIRE(at != std::string::npos);
    shop.api.updatesBody.replace(at, 7, "\"1.5.0\"");
    shop.controller->setBetaUpdates(true);
    REQUIRE(waitFor([&] {
        const auto& u = shop.controller->view().update;
        return u && u->update && u->update->version == "1.5.0";
    }));
    waitFor([] { return false; }, 100);
    CHECK(shows(*shop.screens, "Downloading version 1.4.0: "));
    CHECK(visibleButtonTexts(*shop.screens).count("Cancel") == 1);
    CHECK(visibleButtonTexts(*shop.screens).count("Download 1.5.0") == 0);
    // The licence is removed from this computer: the download can still be seen and stopped.
    shop.controller->deactivate();
    REQUIRE(waitFor(
        [&] { return shop.controller->view().snapshot.state == LicenseState::Unlicensed; }));
    REQUIRE(waitFor([&] { return visibleButtonTexts(*shop.screens).count("Cancel") == 1; }));
    // Under the tabs' body, not where it was on the licence's screen.
    for (const auto& size : {std::pair{440, 380}, std::pair{520, 500}, std::pair{960, 800}}) {
        shop.screens->setSize(size.first, size.second);
        for (const auto& w : misfits(*shop.screens)) {
            FAIL_CHECK(size.first << ": " << w);
        }
        CHECK(visibleButtonTexts(*shop.screens).count("Cancel") == 1);
    }
    button(*shop.screens, "Cancel").onClick();
    REQUIRE(waitFor([&] { return shop.phase() == Phase::Idle; }));
    REQUIRE(waitFor([&] { return shop.files().isEmpty(); }));
    REQUIRE(waitFor([&] { return visibleButtonTexts(*shop.screens).count("Cancel") == 0; }));
}

namespace {

/// A trial offered 1.4.0 as the server answers a trial: no installer.
void trialWithOffer(Shop& shop) {
    shop.api.updatesBody =
        R"({"code":"UPDATE_AVAILABLE","update":{"version":"1.4.0","notes":""},"newest":null,)"
        R"("download_url":"https://portal.example.com/downloads?license=x"})";
    shop.open();
    shop.controller->startTrial("me@example.com");
    REQUIRE(waitFor([&] { return shop.controller->view().update.has_value(); }));
}

} // namespace

// The portal has nothing for a trial, so its update points at the seller, never at the portal.
TEST_CASE("download screens: a trial's update is the seller's to sell", "[download]") {
    Shop shop;
    shop.buy = "https://shop.example.com/meridian";
    trialWithOffer(shop);
    REQUIRE(waitFor([&] { return visibleButtonTexts(*shop.screens).count("Buy to update") == 1; }));
    CHECK(shows(*shop.screens, "Version 1.4.0 is available from the seller."));
    CHECK(visibleButtonTexts(*shop.screens).count("Download 1.4.0") == 0);
    CHECK(visibleButtonTexts(*shop.screens).count("Skip this version") == 1);
    const auto line = afterglow::juce_adapter::updateLine(shop.controller->view());
    CHECK(line.text == "Version 1.4.0 is available from the seller.");
    CHECK(line.button == "Buy to update");
    fitsAndSnapshot(*shop.screens, "update-trial");
    button(*shop.screens, "Buy to update").onClick();
    CHECK(shop.opened == std::vector<juce::String>{"https://shop.example.com/meridian"});
}

TEST_CASE("download screens: a trial's update without a buy link is words alone", "[download]") {
    Shop shop;
    trialWithOffer(shop);
    REQUIRE(waitFor(
        [&] { return shows(*shop.screens, "Version 1.4.0 is available from the seller."); }));
    CHECK(visibleButtonTexts(*shop.screens).count("Download 1.4.0") == 0);
    CHECK(visibleButtonTexts(*shop.screens).count("Buy to update") == 0);
    CHECK(visibleButtonTexts(*shop.screens).count("Open download page") == 0);
    CHECK(afterglow::juce_adapter::updateLine(shop.controller->view()).button.isEmpty());
    CHECK(shop.opened.empty());
}

// A server that still names a trial's installer refuses its link: the same plain words.
TEST_CASE("download screens: a trial's refused link says it is the seller's", "[download]") {
    Shop shop;
    shop.buy = "https://shop.example.com/meridian";
    shop.api.linkRefusal = "TRIAL_NO_DOWNLOAD";
    shop.open();
    shop.controller->startTrial("me@example.com");
    REQUIRE(
        waitFor([&] { return visibleButtonTexts(*shop.screens).count("Download 1.4.0") == 1; }));
    button(*shop.screens, "Download 1.4.0").onClick();
    REQUIRE(waitFor([&] { return shop.phase() == Phase::Failed; }));
    CHECK(shop.controller->view().download.failure == "TRIAL_NO_DOWNLOAD");
    REQUIRE(waitFor([&] { return visibleButtonTexts(*shop.screens).count("Buy to update") == 1; }));
    CHECK(shows(*shop.screens, "Version 1.4.0 is available from the seller."));
    CHECK_FALSE(shows(*shop.screens, "didn't download"));
    CHECK(visibleButtonTexts(*shop.screens).count("Open download page") == 0);
    CHECK(shop.cdn->fetches == 0);
}
