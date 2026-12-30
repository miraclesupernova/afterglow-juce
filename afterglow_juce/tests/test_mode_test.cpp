// "Test mode" in the licence window: in every state of a build with a test key, whatever the
// theme does, and in no live build.
#include "build_key.hpp"
#include "juce_harness.hpp"
#include "screen_probe.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cstdlib>

using namespace afterglow::juce_adapter;
using afterglow::test::buildKey;
using afterglow::test::misfits;
using afterglow::test::visible;
using afterglow::test::waitFor;

namespace {

constexpr ScreenLanguage kLanguages[] = {ScreenLanguage::English, ScreenLanguage::German,
                                         ScreenLanguage::Japanese};

/// These tests' build, with a key of its own until the test ends.
struct BuildWith {
    explicit BuildWith(const char* key) { buildKey() = key; }
    ~BuildWith() { buildKey().clear(); }
    BuildWith(const BuildWith&) = delete;
    BuildWith& operator=(const BuildWith&) = delete;
};

detail::TestModeMark* markIn(ActivationComponent& s) {
    const auto marks = visible<detail::TestModeMark>(s);
    return marks.empty() ? nullptr : marks.front();
}

Branding meridian() {
    Branding b;
    b.productName = "Meridian";
    b.productVersion = "1.3.2";
    return b;
}

/// The strongest contrast between what is drawn at c and the box behind its words.
double drawnContrast(ActivationComponent& s, juce::Component& c) {
    const auto image = s.createComponentSnapshot(c.getBounds(), true, 2.0F);
    const auto box = image.getPixelAt(image.getWidth() / 2, 4);
    double most = 1.0;
    for (int y = 4; y < image.getHeight() - 4; ++y) {
        for (int x = 6; x < image.getWidth() - 6; ++x) {
            most = std::max(most, contrastRatio(image.getPixelAt(x, y), box));
        }
    }
    return most;
}

} // namespace

TEST_CASE("test mode: every state of a test build says so, at every size and in every language",
          "[screens][testmode]") {
    const BuildWith key("agpk_test_abc");
    for (const auto language : kLanguages) {
        for (const auto& branding : {meridian(), Branding{}}) {
            ScreenPreviewOptions o;
            o.text = ScreenText::in(language);
            o.sizes = {{ActivationWindow::kMinWidth, ActivationWindow::kMinHeight},
                       {ActivationWindow::kWidth, ActivationWindow::kHeight},
                       {ActivationWindow::kMaxWidth, ActivationWindow::kMaxHeight}};
            forEachScreenState(branding, o, [&](const juce::String& state, ActivationComponent& s) {
                INFO(state << ", " << s.getWidth() << ", " << static_cast<int>(language));
                auto* mark = markIn(s);
                REQUIRE(mark != nullptr);
                CHECK(mark->getText() == (*o.text)(Msg::BadgeTestMode));
                CHECK(mark->getWidth() == mark->bestWidth());
                const auto wrong = misfits(s);
                for (const auto& w : wrong) {
                    UNSCOPED_INFO(w);
                }
                CHECK(wrong.empty());
            });
        }
    }
}

TEST_CASE("test mode: a live build has no mark", "[screens][testmode]") {
    for (const char* key : {"agpk_live_abc", ""}) {
        const BuildWith build(key);
        forEachScreenState(meridian(), {}, [&](const juce::String& state, ActivationComponent& s) {
            INFO(state);
            CHECK(markIn(s) == nullptr);
        });
    }
}

TEST_CASE("test mode: a long product name gives way to the mark", "[screens][testmode]") {
    const BuildWith key("agpk_test_abc");
    Branding b = meridian();
    b.productName = juce::String::repeatedString("Meridian ", 12).trim();
    ScreenPreviewOptions o;
    o.sizes = {{ActivationWindow::kMinWidth, ActivationWindow::kMinHeight}};
    forEachScreenState(b, o, [&](const juce::String&, ActivationComponent& s) {
        auto* mark = markIn(s);
        REQUIRE(mark != nullptr);
        CHECK(mark->getWidth() == mark->bestWidth());
        CHECK(misfits(s).empty());
    });
}

TEST_CASE("test mode: no theme or words of the plugin's hide the mark", "[screens][testmode]") {
    const BuildWith key("agpk_test_abc");
    Branding b = meridian();
    b.poweredBy = false;
    b.adjustTheme = [](Theme& t) { // the mark's words, box and line in the window's colour
        t.text = t.bg;
        t.warn = {t.bg, t.bg, t.bg};
        t.type.caption = 0.1F;
    };
    ScreenPreviewOptions o;
    o.text = std::make_shared<const ScreenText>(ScreenText::Overrides{{"badge.test_mode", " "}});
    forEachScreenState(b, o, [&](const juce::String& state, ActivationComponent& s) {
        if (state != "licensed") {
            return;
        }
        auto* mark = markIn(s);
        REQUIRE(mark != nullptr);
        CHECK(mark->getText() == "Test mode");
        CHECK(drawnContrast(s, *mark) >= 4.5);
    });
}

TEST_CASE("test mode: the words are drawn legibly in both themes", "[screens][testmode]") {
    const BuildWith key("agpk_test_abc");
    for (const auto appearance : {Branding::Appearance::Dark, Branding::Appearance::Light}) {
        Branding b = meridian();
        b.appearance = appearance;
        forEachScreenState(b, {}, [&](const juce::String& state, ActivationComponent& s) {
            if (state == "licensed") {
                CHECK(drawnContrast(s, *markIn(s)) >= 4.5);
            }
        });
    }
}

// Before the worker's first answer the window asks the build itself, so "Checking your
// licence..." has the mark too; after it, the controller's own configuration says.
TEST_CASE("test mode: a window has the mark from its first frame", "[screens][testmode][a11y]") {
    const BuildWith key("agpk_test_abc");
    LicenseController controller([] { return std::unique_ptr<Backend>(); }); // never answers
    ActivationComponent screens(controller);
    screens.setSize(520, 500);
    screens.addToDesktop(0);
    screens.setVisible(true);
    auto* mark = markIn(screens);
    REQUIRE(mark != nullptr);
    auto* reader = mark->getAccessibilityHandler();
    REQUIRE(reader != nullptr);
    CHECK(reader->getTitle() == "Test mode");
    screens.removeFromDesktop();
}

TEST_CASE("test mode: the controller's View says which build it is", "[controller][testmode]") {
    afterglow::test::FakeClock clock{1'795'780'800};
    afterglow::test::FakeApi api{clock};
    for (const bool test : {true, false}) {
        LicenseController controller([&] {
            auto config = afterglow::test::pluginConfig(api);
            config.publishableKey = test ? "agpk_test_fake" : "agpk_live_fake";
            return std::make_unique<afterglow::test::FakeBackend>(
                config, clock, api, std::make_shared<afterglow::test::SharedFile>());
        });
        ActivationComponent screens(controller);
        controller.start();
        REQUIRE(waitFor([&] {
            return controller.view().snapshot.state == afterglow::LicenseState::Unlicensed;
        }));
        CHECK(controller.view().testMode == test);
        CHECK(waitFor([&] { return (markIn(screens) != nullptr) == test; }));
    }
}

// For a person to look at: AFTERGLOW_TEST_MODE_DIR=/tmp/marks ... "[.testmodepics]"
TEST_CASE("test mode: pictures of the mark", "[.testmodepics]") {
    const char* dir = std::getenv("AFTERGLOW_TEST_MODE_DIR");
    REQUIRE(dir != nullptr);
    const BuildWith key("agpk_test_abc");
    for (const auto appearance : {Branding::Appearance::Dark, Branding::Appearance::Light}) {
        Branding b = meridian();
        b.appearance = appearance;
        const char* const names[] = {"en", "de", "ja"};
        for (int i = 0; i < 3; ++i) {
            ScreenPreviewOptions o;
            o.text = ScreenText::in(kLanguages[i]);
            o.prefix = juce::String(names[i]) +
                       (appearance == Branding::Appearance::Dark ? "-dark-" : "-light-");
            CHECK_FALSE(previewScreens(b, juce::File(dir), o).isEmpty());
        }
    }
}
