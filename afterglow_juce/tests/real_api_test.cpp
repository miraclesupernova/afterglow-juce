// The controller, its worker, JuceTransport and the feedback outbox against a live API, when
// AFTERGLOW_LIVE_* name a test-mode account, a product and an unused serial on it; skipped without
// them.
#include "juce_harness.hpp"

#include <afterglow/platform/system.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstdlib>

using afterglow::LicenseState;
using afterglow::juce_adapter::JuceTransport;
using afterglow::juce_adapter::LicenseController;

namespace {

std::string env(const char* name) {
    const char* v = std::getenv(name);
    return v != nullptr ? v : "";
}

/// The production ports, but the licence file in memory and a fixed machine ID.
class RealBackend final : public afterglow::juce_adapter::Backend {
  public:
    explicit RealBackend(afterglow::ApiConfig config)
        : transport_(env("AFTERGLOW_LIVE_API")),
          storage_(std::make_shared<afterglow::test::SharedFile>()),
          fingerprint_("4C4C4544-004D-3510-804B-B7C04F56343A"),
          licensing_(std::move(config), afterglow::LicensingPorts{transport_, storage_, lock_,
                                                                  clock_, fingerprint_, entropy_}) {
    }
    afterglow::Licensing& licensing() override { return licensing_; }
    const afterglow::Clock& clock() const override { return clock_; }
    void cancel() override { transport_.cancel(); }
    void resume(int ms) override {
        transport_.setTimeoutMs(ms);
        transport_.reset();
    }

  private:
    JuceTransport transport_;
    afterglow::test::MemoryStorage storage_;
    afterglow::test::FakeLock lock_;
    afterglow::platform::SystemClock clock_;
    afterglow::test::FakeFingerprint fingerprint_;
    afterglow::platform::SystemEntropy entropy_;
    afterglow::Licensing licensing_;
};

} // namespace

TEST_CASE("real API: activate, check and deactivate through the controller", "[real-api]") {
    if (env("AFTERGLOW_LIVE_API").empty()) {
        SKIP("AFTERGLOW_LIVE_API is not set");
    }
    afterglow::ApiConfig config{env("AFTERGLOW_LIVE_ACCOUNT"),
                                env("AFTERGLOW_LIVE_PRODUCT"),
                                env("AFTERGLOW_LIVE_KEY"),
                                {},
                                {"Test Studio Mac", "macOS 15.2", "Test Host", "VST3", "9.9.9"}};
    for (const auto& item : juce::StringArray::fromTokens(env("AFTERGLOW_LIVE_KEYS"), " ", "")) {
        config.keys.push_back(*afterglow::parsePublicKey(
            item.upToFirstOccurrenceOf(":", false, false).toStdString(),
            item.fromFirstOccurrenceOf(":", false, false).toStdString()));
    }
    LicenseController c([config] { return std::make_unique<RealBackend>(config); });
    const auto state = [&] { return c.view().snapshot.state; };
    c.start();
    REQUIRE(afterglow::test::waitFor([&] { return state() == LicenseState::Unlicensed; }));
    c.activate("NOT-A-SERIAL");
    REQUIRE(afterglow::test::waitFor([&] { return !c.view().busy; }, 15'000));
    CHECK(c.view().last.code == "NOT_FOUND");
    c.activate(env("AFTERGLOW_LIVE_SERIAL"));
    REQUIRE(afterglow::test::waitFor([&] { return !c.view().busy; }, 15'000));
    CHECK(state() == LicenseState::Licensed);
    CHECK(c.published().state == LicenseState::Licensed);
    c.checkNow();
    REQUIRE(afterglow::test::waitFor([&] { return !c.view().busy; }, 15'000));
    CHECK(c.view().last.code == "VALID");
    c.deactivate();
    REQUIRE(afterglow::test::waitFor([&] { return !c.view().busy; }, 15'000));
    CHECK(c.view().last.kind == afterglow::Outcome::Kind::Ok);
    CHECK(state() == LicenseState::Unlicensed);
}

// Its own tag: it needs an account that takes feedback, and AFTERGLOW_LIVE_MESSAGE, the text.
TEST_CASE("real API: the feedback form's message is taken", "[real-api-feedback]") {
    if (env("AFTERGLOW_LIVE_API").empty() || env("AFTERGLOW_LIVE_MESSAGE").empty()) {
        SKIP("AFTERGLOW_LIVE_API or AFTERGLOW_LIVE_MESSAGE is not set");
    }
    using afterglow::juce_adapter::FeedbackOutbox;
    auto ports = FeedbackOutbox::pluginPorts();
    ports.config = [] {
        afterglow::juce_adapter::PluginConfig c;
        c.api.accountId = env("AFTERGLOW_LIVE_ACCOUNT");
        c.api.productId = env("AFTERGLOW_LIVE_PRODUCT");
        c.api.publishableKey = env("AFTERGLOW_LIVE_KEY");
        c.apiBase = env("AFTERGLOW_LIVE_API");
        return c;
    };
    ports.from = [] {
        return afterglow::DeviceDetails{"Test Studio Mac", "macOS 15.2", "Test Host", "VST3",
                                        "9.9.9"};
    };
    ports.holderEmail = [] { return juce::String(env("AFTERGLOW_LIVE_EMAIL")); };
    afterglow::juce_adapter::PluginFeedback feedback(ports);
    feedback.open();
    auto& form = feedback.window().form();
    for (auto* c : form.getChildren()) {
        if (auto* e = dynamic_cast<juce::TextEditor*>(c); e != nullptr && e->isMultiLine()) {
            e->setText(juce::String::fromUTF8(env("AFTERGLOW_LIVE_MESSAGE").c_str()));
        }
    }
    CHECK(form.keyPressed(
        juce::KeyPress(juce::KeyPress::returnKey, juce::ModifierKeys::commandModifier, 0)));
    auto& outbox = feedback.outbox();
    CHECK(outbox.state() == FeedbackOutbox::State::Sending);
    REQUIRE(afterglow::test::waitFor(
        [&] { return outbox.state() != FeedbackOutbox::State::Sending; }, 30'000));
    INFO("problem " << static_cast<int>(outbox.problem()));
    CHECK(outbox.state() == FeedbackOutbox::State::Sent);
}
