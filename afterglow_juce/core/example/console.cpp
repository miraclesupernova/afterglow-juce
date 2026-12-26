/// @file console.cpp
/// The SDK's core without JUCE: a licence loaded, checked and, with a serial, activated from a
/// console program. Your framework's plugin does the same on a background thread.
///
///     licence_console FOLDER [SERIAL]
///
/// FOLDER holds the licence file. The one thing the SDK can't bring is a connection:
/// NoConnection below stands where your HTTP client goes, so an activation here says
/// "Unreachable".
#include <afterglow/licensing.hpp>
#include <afterglow/platform/file_lock.hpp>
#include <afterglow/platform/file_storage.hpp>
#include <afterglow/platform/machine_id.hpp>
#include <afterglow/platform/paths.hpp>
#include <afterglow/platform/system.hpp>
#include <chrono>
#include <iostream>
#include <string>

namespace {

/// Your HTTP client goes here: POST or GET kProductionApiBase + request.path with
/// request.headers and request.body, and give back the status and the body. Transport's own
/// comment (ports.hpp) lists what it must and must not do. Status 0 is "no answer", which is
/// always safe: the licence in hand goes on as it does offline.
class NoConnection final : public afterglow::Transport {
  public:
    afterglow::HttpResponse send(const afterglow::HttpRequest&) override { return {}; }
};

/// Your account, product, publishable key and signing keys. These are made up.
afterglow::ApiConfig sellerConfig() {
    afterglow::ApiConfig config;
    config.accountId = "acc_01jdq8m5x3t0b6s8m4w2c9v7ra";
    config.productId = "prd_01jdq8m5x3t0b6s8m4w2c9v7ra";
    config.publishableKey = "agpk_test_yourpublishablekey";
    if (const auto key = afterglow::parsePublicKey("sgk_01jdq8m5x3t0b6s8m4w2c9v7ra",
                                                   "11qYAYKxCrfVS_7TyWQHOg7hcvPapiMlrwIaaPcHURo")) {
        config.keys.push_back(*key);
    }
    config.device.pluginVersion = "1.0.0";
    return config;
}

/// One monotonic clock, for every nowMs.
std::int64_t nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

const char* say(afterglow::Outcome::Kind kind) {
    using Kind = afterglow::Outcome::Kind;
    switch (kind) {
    case Kind::Ok:
        return "Ok";
    case Kind::Denied:
        return "Denied";
    case Kind::Refused:
        return "Refused";
    case Kind::Unreachable:
        return "Unreachable";
    case Kind::Failed:
        return "Failed";
    case Kind::Idle:
        return "Idle";
    case Kind::Waiting:
        return "Waiting";
    }
    return "?";
}

void print(const char* what, const afterglow::Outcome& outcome) {
    std::cout << what << ": " << say(outcome.kind);
    if (!outcome.code.empty()) {
        std::cout << " (" << outcome.code << ")";
    }
    std::cout << "\n";
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "usage: licence_console FOLDER [SERIAL]\n";
        return 2;
    }
    // In a plugin, afterglow::platform::licenseDirectory(accountId, productId) names the folder
    // every format of it shares.
    const std::string folder = argv[1];

    // The ports: five of the six come with the SDK. Each must outlive the Licensing object.
    NoConnection transport;
    afterglow::platform::FileStorage storage(folder);
    afterglow::platform::FileLock lock(afterglow::platform::lockFile(folder));
    afterglow::platform::SystemClock clock;
    afterglow::platform::PlatformFingerprint fingerprint;
    afterglow::platform::SystemEntropy entropy;
    afterglow::Licensing licensing(sellerConfig(),
                                   {transport, storage, lock, clock, fingerprint, entropy});

    // From here, one background thread owns the object. load() reads the file and never the
    // network; tick() does what is due, now and at least every minute.
    print("load", licensing.load(nowMs()));
    print("tick", licensing.tick(nowMs()));
    if (argc > 2) {
        print("activate", licensing.activate(argv[2], nowMs()));
    }

    // Publish this state to your audio thread through an atomic. Each plugin instance keeps a
    // Session: startSession() when it starts, refreshSession() each block. They are pure and
    // real-time safe, and never cut an instance that is playing.
    const afterglow::Snapshot state = licensing.snapshot();
    const afterglow::Session session = afterglow::startSession(state);
    std::cout << "state: " << afterglow::toString(state.state) << "\n"
              << "a new instance plays: "
              << (afterglow::sessionAudioEnabled(session) ? "yes" : "no") << "\n";
    return 0;
}
