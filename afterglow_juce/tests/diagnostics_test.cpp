// Diagnostics: the report a customer copies for support, the lines the plugin's log
// gets, and what neither may ever hold.
#include "juce_harness.hpp"

#include <afterglow/license_cache.hpp>
#include <catch2/catch_test_macros.hpp>
#include <stdexcept>

using afterglow::LicenseState;
using afterglow::juce_adapter::ActivationComponent;
using afterglow::juce_adapter::CallRecord;
using afterglow::juce_adapter::LicenseController;
using afterglow::juce_adapter::detail::RecordingTransport;
using namespace afterglow::test;

namespace {
constexpr std::int64_t kNow = 1'795'780'800; // 2026-11-27T12:00:00Z

struct Rig {
    FakeClock server{kNow};
    FakeClock machine{kNow};
    FakeApi api{server};
    std::shared_ptr<SharedFile> file = std::make_shared<SharedFile>();
    std::function<void(FakeBackend&)> setUp;
    LicenseController controller{[this] {
        auto b = std::make_unique<FakeBackend>(api, machine, api, file);
        b->facts.build = {"Zoë's MacBook", "macOS 15.2", "Ableton Live 12", "VST3", "2.4.1"};
        b->facts.folder = "~/Library/Application Support/Afterglow/acc/prd";
        b->facts.folderExists = true;
        if (setUp) {
            setUp(*b);
        }
        return b;
    }};

    const afterglow::juce_adapter::View& view() { return controller.view(); }
    void activate(const std::string& serial) {
        controller.start();
        REQUIRE(waitFor([&] { return view().snapshot.state == LicenseState::Unlicensed; }));
        controller.activate(serial);
        REQUIRE(waitFor([&] { return view().snapshot.state != LicenseState::Unlicensed; }));
        REQUIRE(waitFor([&] { return !view().busy; }));
    }
};

/// Answers with a fixed status, and keeps what it was sent.
class Fixed final : public afterglow::Transport {
  public:
    int status = 200;
    afterglow::HttpResponse send(const afterglow::HttpRequest&) override { return {status, {}}; }
};
} // namespace

TEST_CASE("diagnostics: the report says what support needs", "[diagnostics]") {
    Rig r;
    r.api.addLicense("SERIAL-1");
    r.activate("SERIAL-1");
    REQUIRE(r.view().snapshot.state == LicenseState::Licensed);
    const juce::String report = r.controller.diagnostics();
    const auto config = r.api.config();
    for (const juce::String& want :
         {juce::String("Afterglow JUCE SDK ") + std::string(afterglow::kSdkVersion) +
              " diagnostics",
          juce::String("Screen as of: 2026-11-27T12:00:00Z"),
          juce::String("Copied: "),
          juce::String("Plugin version: 2.4.1"),
          juce::String("Host: Ableton Live 12"),
          juce::String("OS: macOS 15.2"),
          juce::String("Account: ") + config.accountId,
          juce::String("Product: ") + config.productId,
          juce::String("Mode: test"),
          juce::String("Signing keys: ") + config.keys.front().id,
          juce::String("Device ID: ") + deviceIdFor(kMachineA),
          juce::String("Identified by: IOPlatformUUID (macos, fingerprint spec v1)"),
          juce::String("State: Licensed"),
          juce::String("Licence ID: ") + r.view().licenseId,
          juce::String("Answer: VALID"),
          juce::String("Last action: activate at "),
          juce::String("Folder: ~/Library/Application Support/Afterglow/acc/prd"),
          juce::String("Last failure: none"),
          juce::String("2026-11-27T12:00:00Z POST /v1/client/activations 200 "),
          juce::String(" ms agr_"),
          juce::String("Migration settled: yes")}) {
        INFO(want);
        CHECK(report.contains(want));
    }
    CHECK_FALSE(report.contains("API:")); // the production API isn't named
}

// Safe to paste in public: nothing that identifies the person, unlocks the licence, or
// could be used as this computer.
TEST_CASE("diagnostics: never a secret or a personal value", "[diagnostics]") {
    Rig r;
    r.api.addLicense("SERIAL-1").ownerClaims =
        R"(,"customer_name":"Ada Lovelace","customer_email":"ada@example.com")";
    r.activate("SERIAL-1");
    const auto file = afterglow::decodeLicenseCache(*r.file->blob);
    REQUIRE(file);
    REQUIRE_FALSE(file->credential.empty());
    REQUIRE(r.controller.licensedTo()); // the owner is in hand, and stays out of the report
    const juce::String report = r.controller.diagnostics();
    for (const std::string& never :
         {file->credential, file->token, std::string("SERIAL-1"), std::string(kMachineA),
          std::string("Zoë"), std::string("Ada Lovelace"), std::string("ada@example.com"),
          r.api.config().publishableKey}) {
        INFO(never);
        CHECK_FALSE(report.contains(juce::String(never)));
    }
}

// Copied before the licence was first read: no ID yet, and no reason, since nothing failed.
TEST_CASE("diagnostics: before the first read, the device is not read yet", "[diagnostics]") {
    Rig r;
    const juce::String report = r.controller.diagnostics();
    CHECK(report.contains("Device ID: not read yet"));
    CHECK_FALSE(report.contains("Device ID: none"));
}

// The seller's own ID or the computer's name: the report says which, and why the name.
TEST_CASE("diagnostics: what identified the computer, and why", "[diagnostics]") {
    using afterglow::DeviceIdentity;
    afterglow::juce_adapter::View v;
    v.nowUnix = kNow;
    v.diagnostics.device.platform = "linux";
    v.diagnostics.device.spec = 1;
    v.diagnostics.device.basis = DeviceIdentity::Basis::ComputerName;
    v.diagnostics.device.source = "the computer's name";
    v.diagnostics.device.platformProblem = DeviceIdentity::Problem::NoMachineId;
    v.diagnostics.device.deviceId = "agn1_7bd89ce6b6d56d9a8fd8d900d6611fd0";
    juce::String report = afterglow::juce_adapter::diagnosticsReport(v, kNow);
    CHECK(report.contains("Device ID: agn1_7bd89ce6b6d56d9a8fd8d900d6611fd0"));
    CHECK(report.contains("Identified by: the computer's name, as the system gave no machine ID "
                          "(linux, fingerprint spec v1)"));
    v.diagnostics.device.basis = DeviceIdentity::Basis::Seller;
    v.diagnostics.device.source = "the plugin's own machine ID";
    v.diagnostics.device.platformProblem = DeviceIdentity::Problem::NoProblem;
    v.diagnostics.device.problem = DeviceIdentity::Problem::Unusable;
    v.diagnostics.device.deviceId.clear();
    report = afterglow::juce_adapter::diagnosticsReport(v, kNow);
    CHECK(report.contains("Device ID: none, the plugin's own machine ID was refused"));
    CHECK(report.contains("Identified by: the plugin's own machine ID (linux"));
}

// A download's phase and outcome, and the skipped version; the saved file by name alone, since
// its folder's path holds the user's name.
TEST_CASE("diagnostics: the update's download and the skipped version", "[diagnostics]") {
    using Phase = afterglow::juce_adapter::DownloadView::Phase;
    afterglow::juce_adapter::View v;
    v.nowUnix = kNow;
    juce::String report = afterglow::juce_adapter::diagnosticsReport(v, kNow);
    CHECK(report.contains("Skipped version: none"));
    CHECK(report.contains("Update download: none"));
    v.skippedVersion = "1.4.0";
    v.download.version = "1.5.0";
    v.download.phase = Phase::Downloading;
    v.download.size = 1000;
    v.download.received = 420;
    report = afterglow::juce_adapter::diagnosticsReport(v, kNow);
    CHECK(report.contains("Skipped version: 1.4.0"));
    CHECK(report.contains("Update download: 1.5.0: 42% of 1000 bytes"));
    v.download.phase = Phase::Saved;
    v.download.file = juce::File::getSpecialLocation(juce::File::userHomeDirectory)
                          .getChildFile("Downloads")
                          .getChildFile("Meridian 1.5.0.pkg");
    report = afterglow::juce_adapter::diagnosticsReport(v, kNow);
    CHECK(report.contains("Update download: 1.5.0: saved as Meridian 1.5.0.pkg"));
    CHECK_FALSE(report.contains(v.download.file.getParentDirectory().getFullPathName()));
    v.download.phase = Phase::Failed;
    v.download.failure = "DOWNLOAD_CORRUPT";
    report = afterglow::juce_adapter::diagnosticsReport(v, kNow);
    CHECK(report.contains("Update download: 1.5.0: failed, DOWNLOAD_CORRUPT"));
}

// The View may be older than the moment of copying; both times are given.
TEST_CASE("diagnostics: the report gives when it was copied", "[diagnostics]") {
    afterglow::juce_adapter::View v;
    v.nowUnix = kNow;
    const juce::String report = afterglow::juce_adapter::diagnosticsReport(v, kNow + 3600);
    CHECK(report.contains("Copied: 2026-11-27T13:00:00Z"));
    CHECK(report.contains("Screen as of: 2026-11-27T12:00:00Z"));
}

TEST_CASE("diagnostics: a storage failure is kept with its time", "[diagnostics]") {
    Rig r;
    r.api.addLicense("SERIAL-1");
    r.file->failWrites = true;
    r.activate("SERIAL-1");
    const juce::String report = r.controller.diagnostics();
    CHECK(report.contains("Last failure: FILE_NOT_SAVED at 2026-11-27T12:00:00Z"));
    CHECK(report.contains("Waiting to save: yes"));
}

TEST_CASE("diagnostics: the log gets each call and change of state", "[diagnostics]") {
    Rig r;
    std::vector<juce::String> lines;
    r.setUp = [&](FakeBackend& b) { b.sink = [&](const juce::String& l) { lines.push_back(l); }; };
    r.api.addLicense("SERIAL-1");
    r.activate("SERIAL-1");
    REQUIRE(waitFor([&] { return lines.size() >= 3; }));
    const auto has = [&](const char* part) {
        return std::any_of(lines.begin(), lines.end(),
                           [&](const juce::String& l) { return l.contains(part); });
    };
    CHECK(has(" state Unlicensed"));
    CHECK(has(" state Unlicensed -> Licensed (VALID)"));
    CHECK(has(" POST /v1/client/activations 200 "));
    for (const auto& l : lines) {
        CHECK_FALSE(l.contains("SERIAL-1"));
    }
}

TEST_CASE("diagnostics: a log that throws is called no more", "[diagnostics]") {
    Rig r;
    int calls = 0;
    r.setUp = [&](FakeBackend& b) {
        b.sink = [&](const juce::String&) {
            ++calls;
            throw std::runtime_error("the seller's logger is broken");
        };
    };
    r.api.addLicense("SERIAL-1");
    r.activate("SERIAL-1");
    r.controller.checkNow();
    REQUIRE(waitFor([&] { return !r.view().busy; }));
    juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
    CHECK(calls == 1);
    CHECK(r.view().snapshot.state == LicenseState::Licensed);
}

// An update check that got no usable answer publishes nothing of its own; its call still
// reaches the report.
TEST_CASE("diagnostics: a call no View showed is shown", "[diagnostics]") {
    Rig r;
    r.api.addLicense("SERIAL-1");
    r.api.updatesBody = "not JSON";
    r.activate("SERIAL-1");
    CHECK(waitFor([&] {
        const auto& calls = r.view().diagnostics.facts.calls;
        return !calls.empty() && juce::String(calls.front().path).endsWith("/updates");
    }));
}

TEST_CASE("diagnostics: Copy diagnostics, on every screen", "[diagnostics][screens]") {
    Rig r;
    r.api.addLicense("SERIAL-1");
    ActivationComponent screen(r.controller);
    screen.setSize(520, 500);
    juce::String copied;
    screen.setClipboard([&](const juce::String& text) { copied = text; });
    const auto copyButton = [&]() -> juce::Button* {
        for (auto* child : screen.getChildren()) {
            if (auto* b = dynamic_cast<juce::TextButton*>(child);
                b != nullptr && b->getButtonText() == "Copy diagnostics") {
                return b;
            }
        }
        return nullptr;
    };
    r.activate("SERIAL-1");
    for (const bool licensed : {true, false}) {
        INFO("licensed " << licensed);
        if (!licensed) {
            r.controller.deactivate();
            REQUIRE(waitFor([&] { return r.view().snapshot.state == LicenseState::Unlicensed; }));
            REQUIRE(waitFor([&] { return !r.view().busy; }));
        }
        auto* b = copyButton();
        REQUIRE(b != nullptr);
        CHECK(b->isVisible());
        CHECK_FALSE(b->getBounds().isEmpty());
        copied.clear();
        b->onClick();
        // The same report, but for when it was made: "Copied:" may be a second later.
        const auto withoutCopied = [](const juce::String& report) {
            auto lines = juce::StringArray::fromLines(report);
            for (int i = lines.size() - 1; i >= 0; --i) {
                if (lines[i].startsWith("Copied: ")) {
                    lines.remove(i);
                }
            }
            return lines.joinIntoString("\n");
        };
        CHECK(copied.contains("\nCopied: "));
        CHECK(withoutCopied(copied) == withoutCopied(r.controller.diagnostics()));
        CHECK(copied.startsWith("Afterglow JUCE SDK"));
        bool said = false;
        for (auto* child : screen.getChildren()) {
            if (auto* l = dynamic_cast<juce::Label*>(child)) {
                said = said || l->getText() == afterglow::juce_adapter::kDiagnosticsCopied;
            }
        }
        CHECK(said);
    }
}

TEST_CASE("diagnostics: times in UTC, and the call line", "[diagnostics]") {
    using afterglow::juce_adapter::isoTime;
    CHECK(isoTime(0) == "-");
    CHECK(isoTime(kNow) == "2026-11-27T12:00:00Z");
    CHECK(isoTime(951'782'400) == "2000-02-29T00:00:00Z");
    CHECK(isoTime(-1) == "1969-12-31T23:59:59Z");
    CHECK(isoTime(253'402'300'799) == "9999-12-31T23:59:59Z");
    CallRecord c;
    c.atUnix = kNow;
    c.method = "POST";
    c.path = "/v1/client/activations";
    c.ms = 30'012;
    CHECK(afterglow::juce_adapter::callLine(c) ==
          "2026-11-27T12:00:00Z POST /v1/client/activations no answer 30012 ms");
    c.status = 200;
    c.requestId = "agr_0123456789abcdef";
    CHECK(afterglow::juce_adapter::callLine(c).endsWith(" 200 30012 ms agr_0123456789abcdef"));
}

TEST_CASE("diagnostics: the home folder is written as ~", "[diagnostics]") {
    using afterglow::juce_adapter::withoutHome;
    CHECK(withoutHome("/Users/zoe/Library/A", "/Users/zoe") == "~/Library/A");
    CHECK(withoutHome("C:\\Users\\Zoë\\AppData\\Local\\A", "C:\\Users\\Zoë") ==
          "~\\AppData\\Local\\A");
    CHECK(withoutHome("/Users/zoey/Library", "/Users/zoe") == "/Users/zoey/Library");
    CHECK(withoutHome("/opt/A", "") == "/opt/A");
}

TEST_CASE("RecordingTransport keeps the last ten calls, newest first", "[diagnostics]") {
    FakeClock clock{kNow};
    Fixed inner;
    RecordingTransport t(inner, clock);
    for (int i = 0; i < 12; ++i) {
        afterglow::HttpRequest req;
        req.method = "POST";
        req.path = "/v1/client/x" + std::to_string(i) + "?licence=lic_1";
        req.headers.emplace("Request-Id", "agr_" + std::to_string(i));
        inner.status = i == 11 ? 0 : 200;
        t.send(req);
    }
    const auto calls = t.recent();
    REQUIRE(calls.size() == RecordingTransport::kKept);
    CHECK(t.made() == 12);
    CHECK(calls.front().seq == 12);
    CHECK(calls.front().path == "/v1/client/x11"); // the query stays out
    CHECK(calls.front().status == 0);
    CHECK(calls.front().requestId == "agr_11");
    CHECK(calls.back().path == "/v1/client/x2");
}
