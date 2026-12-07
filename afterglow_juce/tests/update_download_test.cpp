// UpdateDownload on its own: a cancel that lands after the last byte still wins over the
// next download, and where installers go when a computer has no Downloads folder.
#include "juce_harness.hpp"

#include <afterglow/sha256.hpp>
#include <catch2/catch_test_macros.hpp>
#include <condition_variable>
#include <mutex>
#include <thread>

using afterglow::DownloadLink;
using afterglow::juce_adapter::DownloadView;
using afterglow::juce_adapter::InstallerFetch;
using afterglow::juce_adapter::JuceTransport;
using afterglow::juce_adapter::UpdateDownload;

namespace {

const std::string kBody(50'000, 'q');

/// Hands over the whole body, then holds its answer (200) until released.
class GatedFetch final : public InstallerFetch {
  public:
    std::mutex m;
    std::condition_variable cv;
    bool released = false;
    std::atomic<bool> delivered{false};

    int fetch(const std::string&, const JuceTransport::Sink& sink) override {
        sink(reinterpret_cast<const std::uint8_t*>(kBody.data()), kBody.size());
        delivered = true;
        std::unique_lock<std::mutex> lock(m);
        cv.wait(lock, [this] { return released; });
        return 200; // the bytes all came: a cancel after them must still win
    }
    void cancel() override {}
    void reset() override {}
    void release() {
        {
            const std::lock_guard<std::mutex> lock(m);
            released = true;
        }
        cv.notify_all();
    }
};

DownloadLink link() {
    afterglow::Sha256 h;
    h.update(kBody);
    DownloadLink l;
    l.kind = DownloadLink::Kind::Ready;
    l.url = "https://cdn.example/i";
    l.installer = {"art_01jdq8m5x3t0b6s8m4w2c9v7rb", "Meridian 1.4.0.pkg", kBody.size(),
                   h.finishHex()};
    return l;
}

bool waitUntil(const std::function<bool()>& done) {
    for (int i = 0; i < 1'000 && !done(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return done();
}

} // namespace

TEST_CASE("update download: a cancel after the last byte still wins over the next download",
          "[download]") {
    juce::TemporaryFile scratch;
    const juce::File folder = scratch.getFile();
    REQUIRE(folder.createDirectory());
    auto owned = std::make_unique<GatedFetch>();
    GatedFetch& fetch = *owned;
    UpdateDownload d([] {});
    d.attach(std::move(owned), folder);
    REQUIRE(d.begin("1.4.0"));
    d.start(link());
    REQUIRE(waitUntil([&] { return fetch.delivered.load(); }));
    d.cancel();
    CHECK(d.state().phase == DownloadView::Phase::Idle);
    // The customer asks again at once: the worker's begin() waits for the cancelled thread.
    std::thread again([&] { d.begin("1.4.0"); });
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    fetch.release();
    again.join();
    // Cancelled means nothing kept: no installer, no part file.
    CHECK(folder.findChildFiles(juce::File::findFiles, false, "*").isEmpty());
    folder.deleteRecursively();
}

TEST_CASE("update download: installers go to Downloads, else the desktop, else a new Downloads",
          "[download]") {
    juce::TemporaryFile scratch;
    const juce::File home = scratch.getFile();
    const juce::File desktop = home.getChildFile("Desktop");
    const juce::File downloads = home.getChildFile("Downloads");
    REQUIRE(home.createDirectory());
    // Neither: a Downloads folder (made when the download starts), never a Desktop.
    CHECK(afterglow::juce_adapter::installerFolder(home, desktop) == downloads);
    REQUIRE(desktop.createDirectory());
    CHECK(afterglow::juce_adapter::installerFolder(home, desktop) == desktop);
    REQUIRE(downloads.createDirectory());
    CHECK(afterglow::juce_adapter::installerFolder(home, desktop) == downloads);
    home.deleteRecursively();
}
