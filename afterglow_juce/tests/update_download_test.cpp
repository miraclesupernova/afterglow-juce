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
using afterglow::juce_adapter::detail::UpdateDownload;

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

DownloadLink linkNamed(const std::string& fileName) {
    DownloadLink l = link();
    l.installer.fileName = fileName;
    return l;
}

/// Serves the body in two halves, running between (another writer, say) after the first.
class TwoHalves final : public InstallerFetch {
  public:
    std::function<void()> between;
    int fetch(const std::string&, const JuceTransport::Sink& sink) override {
        const auto* b = reinterpret_cast<const std::uint8_t*>(kBody.data());
        const std::size_t half = kBody.size() / 2;
        if (!sink(b, half)) {
            return 0;
        }
        if (between) {
            between();
        }
        return sink(b + half, kBody.size() - half) ? 200 : 0;
    }
    void cancel() override {}
    void reset() override {}
};

/// Downloads link into folder and waits for the end.
DownloadView downloaded(const juce::File& folder, const DownloadLink& l,
                        std::unique_ptr<TwoHalves> fetch = std::make_unique<TwoHalves>()) {
    UpdateDownload d([] {});
    d.attach(std::move(fetch), folder);
    REQUIRE(d.begin("1.4.0"));
    d.start(l);
    REQUIRE(waitUntil([&] { return !d.state().active(); }));
    return d.state();
}

juce::StringArray names(const juce::File& folder) {
    juce::StringArray out;
    for (const auto& f : folder.findChildFiles(juce::File::findFiles, false, "*")) {
        out.add(f.getFileName());
    }
    out.sort(false);
    return out;
}

} // namespace

TEST_CASE("update download: a file is named in its folder, never by a path", "[download]") {
    juce::TemporaryFile scratch;
    const juce::File folder = scratch.getFile();
    using afterglow::juce_adapter::detail::fileIn;
    CHECK(fileIn(folder, "Meridian 1.4.0.pkg") == folder.getChildFile("Meridian 1.4.0.pkg"));
    // To juce::File::getChildFile a leading "~" is a home folder on macOS and Linux.
    CHECK(fileIn(folder, "~root").getParentDirectory() == folder);
    CHECK(fileIn(folder, "~root").getFileName() == "~root");
    CHECK(fileIn(folder, "~").getParentDirectory() == folder);
    for (const char* refused : {"", ".", "..", "a/b", "a\\b", "/etc/passwd"}) {
        INFO(refused);
        CHECK(fileIn(folder, refused) == juce::File());
    }
    CHECK(fileIn(juce::File(), "Meridian 1.4.0.pkg") == juce::File());
}

TEST_CASE("update download: a name starting with a tilde stays in the folder", "[download]") {
    juce::TemporaryFile scratchFolder;
    juce::TemporaryFile scratchCwd;
    const juce::File folder = scratchFolder.getFile();
    const juce::File cwd = scratchCwd.getFile();
    REQUIRE(folder.createDirectory());
    REQUIRE(cwd.createDirectory());
    const juce::File before = juce::File::getCurrentWorkingDirectory();
    REQUIRE(cwd.setAsCurrentWorkingDirectory()); // a host's: "/" or the home folder
    const DownloadView v = downloaded(folder, linkNamed("~meridian.pkg"));
    REQUIRE(before.setAsCurrentWorkingDirectory());
    INFO("saved as " << v.file.getFullPathName());
    CHECK(v.phase == DownloadView::Phase::Saved);
    CHECK(v.file.getParentDirectory() == folder);
    CHECK(names(folder) == juce::StringArray{v.file.getFileName()});
    CHECK(cwd.findChildFiles(juce::File::findFilesAndDirectories, true, "*").isEmpty());
    folder.deleteRecursively();
    cwd.deleteRecursively();
}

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
    CHECK(afterglow::juce_adapter::detail::installerFolder(home, desktop) == downloads);
    REQUIRE(desktop.createDirectory());
    CHECK(afterglow::juce_adapter::detail::installerFolder(home, desktop) == desktop);
    REQUIRE(downloads.createDirectory());
    CHECK(afterglow::juce_adapter::detail::installerFolder(home, desktop) == downloads);
    home.deleteRecursively();
}

// Two formats of one plugin downloading at once each write a part file of their own: a part
// file already there is never opened, and its bytes are never kept as this download's.
TEST_CASE("update download: a part file already there is another download's", "[download]") {
    juce::TemporaryFile scratch;
    const juce::File folder = scratch.getFile();
    REQUIRE(folder.createDirectory());
    const juce::File theirs = folder.getChildFile("Meridian 1.4.0.pkg.update.part");
    REQUIRE(theirs.replaceWithText("another format's download"));
    auto fetch = std::make_unique<TwoHalves>();
    juce::StringArray during;
    fetch->between = [&] { during = names(folder); };
    const DownloadView v = downloaded(folder, link(), std::move(fetch));
    CHECK(during == juce::StringArray{"Meridian 1.4.0.pkg.update (2).part",
                                      "Meridian 1.4.0.pkg.update.part"});
    CHECK(v.phase == DownloadView::Phase::Saved);
    CHECK(v.file.loadFileAsString().toStdString() == kBody);
    CHECK(theirs.loadFileAsString() == "another format's download");
}

// A host that crashes mid-download leaves its part file, up to a whole installer each time. The
// next download of that installer clears it away, and nothing else.
TEST_CASE("update download: a crashed download's part file goes with the next one", "[download]") {
    juce::TemporaryFile scratch;
    const juce::File folder = scratch.getFile();
    REQUIRE(folder.createDirectory());
    const auto left = [&folder](const char* name) {
        const juce::File f = folder.getChildFile(name);
        REQUIRE(f.replaceWithText("half"));
        REQUIRE(
            f.setLastModificationTime(juce::Time::getCurrentTime() - juce::RelativeTime::hours(1)));
    };
    left("Meridian 1.4.0.pkg.update.part");
    left("Meridian 1.4.0.pkg.update (3).part");
    left("Meridian 1.4.0.pkg.part"); // a browser's, paused
    left("Other 1.0.0.pkg.update.part");
    auto fetch = std::make_unique<TwoHalves>();
    juce::StringArray during;
    fetch->between = [&] { during = names(folder); };
    const DownloadView v = downloaded(folder, link(), std::move(fetch));
    CHECK(v.phase == DownloadView::Phase::Saved);
    CHECK(during == juce::StringArray{"Meridian 1.4.0.pkg.part", "Meridian 1.4.0.pkg.update.part",
                                      "Other 1.0.0.pkg.update.part"});
    CHECK(names(folder) == juce::StringArray{"Meridian 1.4.0.pkg", "Meridian 1.4.0.pkg.part",
                                             "Other 1.0.0.pkg.update.part"});
    folder.deleteRecursively();
}

// The hash is of the bytes received, so a part file that another program wrote to meanwhile
// would pass it: what is on disk is checked too. On Windows the part file is open for reading
// only by others, so no other program can write to it at all and the download is kept.
TEST_CASE("update download: a part file another program wrote to is not kept", "[download]") {
    juce::TemporaryFile scratch;
    const juce::File folder = scratch.getFile();
    REQUIRE(folder.createDirectory());
    auto fetch = std::make_unique<TwoHalves>();
    bool otherWrote = false; // set on the download's thread: no REQUIRE there, it would hang
    fetch->between = [&folder, &otherWrote] {
        juce::FileOutputStream other(folder.getChildFile("Meridian 1.4.0.pkg.update.part"));
        if (other.openedOk()) { // JUCE opens a file that is there and appends
            otherWrote = other.write(kBody.data(), kBody.size());
        }
    };
    const DownloadView v = downloaded(folder, link(), std::move(fetch));
#if JUCE_WINDOWS
    CHECK_FALSE(otherWrote);
    CHECK(v.phase == DownloadView::Phase::Saved);
    CHECK(v.file.loadFileAsString().toStdString() == kBody);
#else
    CHECK(otherWrote);
    CHECK(v.phase == DownloadView::Phase::Failed);
    CHECK(v.failure == UpdateDownload::kCorrupt);
    CHECK(names(folder).isEmpty());
#endif
}

// "Never replace a file already there" holds for a link the customer keeps under the
// installer's name, even one to nothing: juce::File::exists() follows it, and moveFileTo()
// deletes what is at the target first.
TEST_CASE("update download: a link already under the installer's name is never replaced",
          "[download]") {
    juce::TemporaryFile scratch;
    const juce::File folder = scratch.getFile();
    REQUIRE(folder.createDirectory());
    const juce::File taken = folder.getChildFile("Meridian 1.4.0.pkg");
    if (!juce::File::createSymbolicLink(taken, folder.getFullPathName() + "/nowhere", false)) {
        SKIP("this account can't make links");
    }
    REQUIRE(taken.isSymbolicLink());
    const DownloadView v = downloaded(folder, link());
    CHECK(v.phase == DownloadView::Phase::Saved);
    CHECK(taken.isSymbolicLink());
    CHECK(v.file.getFileName() == "Meridian 1.4.0 (2).pkg");
    CHECK(v.file.loadFileAsString().toStdString() == kBody);
    folder.deleteRecursively();
}
