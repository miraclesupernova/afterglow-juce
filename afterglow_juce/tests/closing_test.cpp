// Closing a plugin: the host waits for it, so it takes a moment whatever the network, the licence
// folder or the server does, and the worker is never killed by force.
#include "juce_harness.hpp"

#include <catch2/catch_test_macros.hpp>
#include <thread>

using afterglow::LicenseState;
using afterglow::juce_adapter::LicenseController;
using namespace afterglow::test;

namespace {
constexpr std::int64_t kNow = 1'795'780'800;
/// An address no one has (TEST-NET-1): a connection to it is never answered, or refused at once
/// where the network says so.
constexpr const char* kNobody = "https://192.0.2.1";

/// Whether JUCE killed a thread that wouldn't stop, which it only logs.
class Killed final : public juce::Logger {
  public:
    Killed() { juce::Logger::setCurrentLogger(this); }
    ~Killed() override { juce::Logger::setCurrentLogger(nullptr); }
    void logMessage(const juce::String& m) override {
        if (m.contains("killing thread")) {
            any = true;
        }
    }
    std::atomic<bool> any{false};
};

struct TempFolder {
    juce::File at = juce::File::getSpecialLocation(juce::File::tempDirectory)
                        .getNonexistentChildFile("afterglow-closing", "");
    TempFolder() { at.createDirectory(); }
    ~TempFolder() { at.deleteRecursively(); }
};

template <typename T> juce::uint32 msToClose(std::unique_ptr<T>& p) {
    const auto t0 = juce::Time::getMillisecondCounter();
    p.reset();
    return juce::Time::getMillisecondCounter() - t0;
}

/// A backend whose lock another process holds: every wait for it runs out.
class BusyFolder final : public afterglow::juce_adapter::Backend {
  public:
    BusyFolder(FakeApi& api, FakeClock& clock, std::shared_ptr<SharedFile> file)
        : clock_(clock), storage_(std::move(file)),
          licensing_(pluginConfig(api), {api, storage_, lock_, clock, fingerprint_, entropy_}) {}
    afterglow::Licensing& licensing() override { return licensing_; }
    const afterglow::Clock& clock() const override { return clock_; }

  private:
    struct Held final : afterglow::Lock {
        bool acquire(int ms) override {
            juce::Thread::sleep(ms);
            return false;
        }
        void release() override {}
    };
    FakeClock& clock_;
    MemoryStorage storage_;
    Held lock_;
    FakeFingerprint fingerprint_{kMachineA};
    CountingEntropy entropy_;
    afterglow::Licensing licensing_;
};
} // namespace

TEST_CASE("closing: a request that can't connect doesn't hold the host", "[closing]") {
    FakeClock clock{kNow};
    FakeApi api{clock};
    TempFolder folder;
    Killed killed;
    auto c = std::make_unique<LicenseController>([&] {
        afterglow::juce_adapter::PluginConfig p;
        p.api = pluginConfig(api);
        p.apiBase = kNobody;
        afterglow::juce_adapter::MachinePorts m;
        m.folder = folder.at.getFullPathName().toStdString();
        m.fingerprint = std::make_unique<FakeFingerprint>(kMachineA);
        m.clock = std::make_unique<FakeClock>(kNow);
        return afterglow::juce_adapter::makeBackend(p, std::move(m));
    });
    c->activate("SERIAL-1");
    juce::Thread::sleep(500);
    CHECK(msToClose(c) < 2'500);
    CHECK_FALSE(killed.any);
}

TEST_CASE("closing: a download that can't connect doesn't hold the host", "[closing]") {
    TempFolder folder;
    auto d = std::make_unique<afterglow::juce_adapter::detail::UpdateDownload>([] {});
    d->attach(afterglow::juce_adapter::makeInstallerFetch(), folder.at);
    REQUIRE(d->begin("1.0.0"));
    afterglow::DownloadLink link;
    link.url = juce::String(kNobody).toStdString() + "/x.pkg";
    link.installer.fileName = "x.pkg";
    link.installer.size = 5;
    link.installer.sha256 = std::string(64, 'a');
    d->start(link);
    juce::Thread::sleep(500);
    CHECK(msToClose(d) < 2'500);
}

TEST_CASE("closing: a licence folder another program holds doesn't add up", "[closing]") {
    FakeClock clock{kNow};
    FakeApi api{clock};
    api.addLicense("F", true);
    Killed killed;
    auto c = std::make_unique<LicenseController>(
        [&] { return std::make_unique<BusyFolder>(api, clock, std::make_shared<SharedFile>()); });
    c->activate("F");
    juce::Thread::sleep(300); // in its first wait for the lock
    CHECK(msToClose(c) < 3'500);
    CHECK_FALSE(killed.any);
    CHECK(api.calls("/release") == 1); // and the seat went back
}

TEST_CASE("closing: a seat the file never got is written on the way out", "[closing]") {
    FakeClock clock{kNow};
    FakeApi api{clock};
    api.addLicense("S");
    auto file = std::make_shared<SharedFile>();
    const auto make = [&] { return std::make_unique<FakeBackend>(api, clock, api, file); };
    {
        file->failWrites = true;
        LicenseController c(make);
        c.activate("S");
        REQUIRE(waitFor([&] { return c.view().snapshot.state == LicenseState::Licensed; }));
        juce::Thread::sleep(50); // the worker is back at its wait
        file->failWrites = false;
    }
    CHECK(file->blob);
}

TEST_CASE("a machine ID that fails at the start doesn't leave a plugin silent", "[closing]") {
    FakeClock clock{kNow};
    FakeApi api{clock};
    api.addLicense("S");
    auto file = std::make_shared<SharedFile>();
    {
        LicenseController c([&] { return std::make_unique<FakeBackend>(api, clock, api, file); });
        c.activate("S");
        REQUIRE(waitFor([&] { return c.view().snapshot.state == LicenseState::Licensed; }));
    }
    LicenseController c([&] {
        auto b = std::make_unique<FakeBackend>(api, clock, api, file);
        b->fingerprint().failedReads = 1;
        return b;
    });
    c.start();
    REQUIRE(waitFor([&] { return c.view().snapshot.state == LicenseState::Licensed; }));
    CHECK(c.view().last.code.empty()); // NO_DEVICE_ID no longer shows
    CHECK_FALSE(c.view().diagnostics.device.deviceId.empty());
}

TEST_CASE("a licence file read late is no longer said to be unreadable", "[closing]") {
    FakeClock clock{kNow};
    FakeApi api{clock};
    api.addLicense("S");
    auto file = std::make_shared<SharedFile>();
    {
        LicenseController c([&] { return std::make_unique<FakeBackend>(api, clock, api, file); });
        c.activate("S");
        REQUIRE(waitFor([&] { return c.view().snapshot.state == LicenseState::Licensed; }));
    }
    file->failReads = true;
    LicenseController c([&] { return std::make_unique<FakeBackend>(api, clock, api, file); });
    c.start();
    REQUIRE(waitFor([&] { return c.view().last.code == afterglow::outcome::kUnreadable; }));
    juce::Thread::sleep(50); // the worker is back at its wait
    file->failReads = false;
    c.setBetaUpdates(true); // wakes it: a tick, sooner than the next one planned
    REQUIRE(waitFor([&] { return c.view().snapshot.state == LicenseState::Licensed; }));
    CHECK(c.view().last.code.empty());
}

#if JUCE_LINUX || JUCE_BSD
TEST_CASE("an answer slower than the connection timeout still arrives", "[closing][transport]") {
    juce::StreamingSocket listener;
    REQUIRE(listener.createListener(0, "127.0.0.1"));
    std::thread server([&] {
        std::unique_ptr<juce::StreamingSocket> c(listener.waitForNextConnection());
        if (c != nullptr) {
            juce::Thread::sleep(2'500);
            const juce::String answer("HTTP/1.1 204 No Content\r\nConnection: close\r\n\r\n");
            c->write(answer.toRawUTF8(), static_cast<int>(answer.getNumBytesAsUTF8()));
        }
    });
    afterglow::juce_adapter::JuceTransport t("http://127.0.0.1:" +
                                             juce::String(listener.getBoundPort()));
    t.setTimeoutMs(1'000);
    afterglow::HttpRequest r;
    r.method = "POST";
    r.path = "/v1/x";
    r.body = "{}";
    CHECK(t.send(r).status == 204);
    server.join();
}
#endif
