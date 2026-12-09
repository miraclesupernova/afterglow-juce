// Branding: the accent's colours agree with the server's, and the screens wear the plugin's
// accent, theme, logo, trial lines and words.
#include "juce_harness.hpp"
#include "screen_probe.hpp"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <fstream>
#include <map>
#include <sstream>

using afterglow::LicenseState;
using afterglow::juce_adapter::ActivationComponent;
using afterglow::juce_adapter::Branding;
using afterglow::juce_adapter::LicenseController;
using afterglow::juce_adapter::ScreenText;
using namespace afterglow::test;

namespace {
constexpr std::int64_t kNow = 1'795'780'800;

std::uint32_t hexColour(const std::string& s) {
    return 0xFF000000U | static_cast<std::uint32_t>(std::stoul(s.substr(1), nullptr, 16));
}

const juce::TextButton* buttonWith(juce::Component& c, const juce::String& text) {
    for (auto* child : c.getChildren()) {
        if (auto* b = dynamic_cast<juce::TextButton*>(child); b && b->getButtonText() == text) {
            return b;
        }
    }
    return nullptr;
}

/// A screen on an unlicensed controller.
struct Screen {
    FakeClock server{kNow};
    FakeClock machine{kNow};
    FakeApi api{server};
    bool trial = true;
    LicenseController controller{[this] {
        auto b = std::make_unique<FakeBackend>(api, machine, api);
        b->trial = trial;
        return b;
    }};
    ActivationComponent screens{controller};

    explicit Screen(bool offersTrial = true) : trial(offersTrial) {
        screens.setSize(520, 500);
        controller.start();
        REQUIRE(
            waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
        REQUIRE(waitFor([&] { return buttonWith(screens, "Activate") != nullptr; }));
    }
};
} // namespace

// Shared with the server's tests, which write the file: the same accent gives the same
// buttons in the plugin as on the seller's checkout.
TEST_CASE("branding: an accent's colours match the server's", "[branding]") {
    std::ifstream in(std::string(AFTERGLOW_VECTORS_DIR) + "/palette.tsv");
    REQUIRE(in);
    int cases = 0;
    for (std::string line; std::getline(in, line);) {
        if (line.empty() || line.rfind("# ", 0) == 0) { // a comment; colours start with #
            continue;
        }
        std::istringstream f(line);
        std::string accent, theme, primary, hover, active, on, adjusted;
        std::getline(f, accent, '\t');
        std::getline(f, theme, '\t');
        std::getline(f, primary, '\t');
        std::getline(f, hover, '\t');
        std::getline(f, active, '\t');
        std::getline(f, on, '\t');
        std::getline(f, adjusted, '\t');
        INFO(line);
        const auto got = afterglow::juce_adapter::deriveAccent(
            juce::Colour(hexColour(accent)),
            theme == "light" ? Branding::Appearance::light : Branding::Appearance::dark);
        CHECK(got.primary == hexColour(primary));
        CHECK(got.primaryHover == hexColour(hover));
        CHECK(got.primaryActive == hexColour(active));
        CHECK(got.onPrimary == hexColour(on));
        CHECK(got.adjusted == (adjusted == "true"));
        ++cases;
    }
    CHECK(cases >= 100);
}

// The palette (0.9.1's slots) is the theme's: neutral graphite without an accent, the derived
// accent with one, on the same neutral background.
TEST_CASE("branding: without an accent, the neutral theme", "[branding]") {
    using afterglow::juce_adapter::brandedPalette;
    using afterglow::juce_adapter::themeFor;
    Branding b;
    b.appearance = Branding::Appearance::dark;
    CHECK(brandedPalette(b).bg == 0xFF161618U); // tokens.json neutral dark bg
    CHECK(brandedPalette(b).primary == 0xFFEDEDEFU);
    CHECK(brandedPalette(b).onPrimary == 0xFF111113U);
    b.appearance = Branding::Appearance::light;
    const auto light = brandedPalette(b);
    CHECK(light.primary == 0xFF18181BU);
    CHECK(light.bg == themeFor(b).bg.getARGB());
    b.accent = juce::Colour(0xFF3B82F6);
    CHECK(brandedPalette(b).primary == themeFor(b).accent.getARGB());
    CHECK(brandedPalette(b).focus == themeFor(b).focus.getARGB());
    CHECK(brandedPalette(b).primary != light.primary);
    CHECK(brandedPalette(b).bg == light.bg);
}

TEST_CASE("branding: the screens in the plugin's colours, theme and logo", "[branding][screens]") {
    Screen s;
    Branding b;
    b.accent = juce::Colour(0xFF3B82F6);
    b.appearance = Branding::Appearance::light;
    auto logo = std::make_unique<juce::DrawablePath>();
    juce::Path square;
    square.addRectangle(0.0F, 0.0F, 20.0F, 10.0F);
    logo->setPath(square);
    logo->setFill(juce::Colour(0xFFFF0000));
    b.logo = std::move(logo);
    s.screens.setBranding(b);
    const auto expected = afterglow::juce_adapter::themeFor(b);
    CHECK(s.screens.getLookAndFeel().findColour(juce::TextButton::buttonOnColourId) ==
          expected.accent);
    CHECK(s.screens.getLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId) ==
          expected.bg);
    // The logo: a red 2:1 shape centred in the 44-pixel tile left of the headline (its rounded
    // corners clip a pixel or two), the headline beside it, the tile's left edge on the
    // column's edge (the serial field's).
    const auto image = s.screens.createComponentSnapshot(s.screens.getLocalBounds(), true, 1.0F);
    const juce::Label* head = nullptr;
    for (auto* child : s.screens.getChildren()) {
        if (auto* l = dynamic_cast<juce::Label*>(child);
            l && l->getText() == "Not activated on this computer") {
            head = l;
        }
    }
    REQUIRE(head != nullptr);
    const int y = head->getBounds().getCentreY();
    int reds = 0, firstRed = -1;
    for (int x = 0; x < head->getX() + 10; ++x) {
        if (image.getPixelAt(x, y) == juce::Colour(0xFFFF0000)) {
            reds += 1;
            firstRed = firstRed < 0 ? x : firstRed;
        }
    }
    CHECK(reds >= 40); // 44 wide, 22 high
    CHECK(reds <= 44);
    CHECK(head->getX() >= firstRed + 44 + 12); // the tile's 44 pixels and a gap
    for (auto* child : s.screens.getChildren()) {
        if (auto* e = dynamic_cast<juce::TextEditor*>(child);
            e && e->getTextToShowWhenEmpty().startsWith("Serial")) {
            CHECK(firstRed >= e->getX());
            CHECK(firstRed <= e->getX() + 2);
        }
    }
    fitsAndSnapshot(s.screens, "branded-light");
}

// A LookAndFeel the plugin set is the plugin's: branding doesn't replace it.
TEST_CASE("branding: the plugin's own LookAndFeel stays", "[branding][screens]") {
    Screen s;
    juce::LookAndFeel_V4 own;
    s.screens.setLookAndFeel(&own);
    Branding b;
    b.accent = juce::Colour(0xFF10B981);
    s.screens.setBranding(b);
    CHECK(&s.screens.getLookAndFeel() == &own);
    s.screens.setLookAndFeel(nullptr);
}

// The theme's text colours reach the labels whoever draws the buttons.
TEST_CASE("branding: the theme colours the labels under the plugin's LookAndFeel",
          "[branding][screens]") {
    Screen s;
    juce::LookAndFeel_V4 own;
    s.screens.setLookAndFeel(&own);
    Branding b;
    b.appearance = Branding::Appearance::light;
    b.trialIncludes = {"Every effect"};
    s.screens.setBranding(b);
    pickTab(s.screens, "Free trial");
    bool found = false;
    for (auto* child : s.screens.getChildren()) {
        if (auto* l = dynamic_cast<juce::Label*>(child); l && l->getText() == "Every effect") {
            found = true;
            CHECK(l->findColour(juce::Label::textColourId) ==
                  afterglow::juce_adapter::themeFor(b).text);
        }
    }
    CHECK(found);
    s.screens.setLookAndFeel(nullptr);
}

TEST_CASE("branding: what the trial includes, while a trial is offered", "[branding][screens]") {
    const auto includes = [](juce::Component& c) -> juce::Label* {
        for (auto* child : c.getChildren()) {
            if (auto* l = dynamic_cast<juce::Label*>(child);
                l && l->getText().contains("Every effect")) {
                return l;
            }
        }
        return nullptr;
    };
    Branding b;
    b.trialIncludes = {"Every effect and preset", "14 days, no card"};
    {
        Screen s;
        s.screens.setBranding(b);
        pickTab(s.screens, "Free trial");
        auto* l = includes(s.screens);
        REQUIRE(l != nullptr);
        CHECK(l->isVisible());
        CHECK_FALSE(l->getBounds().isEmpty());
        fitsAndSnapshot(s.screens, "trial-includes");
    }
    {
        Screen s(false); // no trial tab: the lines are nowhere to be seen
        s.screens.setBranding(b);
        CHECK_FALSE(tabNames(s.screens).contains("Free trial"));
        auto* l = includes(s.screens);
        CHECK((l == nullptr || !l->isVisible()));
    }
}

TEST_CASE("branding: the screens in the plugin's words", "[branding][screens]") {
    Screen s;
    s.screens.setText(std::make_shared<const ScreenText>(ScreenText::Overrides{
        {"button.activate", "Aktivieren"},
        {"button.sign_in", "Mit Ihrem Konto anmelden und diesen Computer freigeben"},
        {"headline.unlicensed", "Auf diesem Computer nicht aktiviert"}}));
    const auto* activate = buttonWith(s.screens, "Aktivieren");
    REQUIRE(activate != nullptr);
    CHECK(buttonWith(s.screens, "Activate") == nullptr);
    // A longer label gets a wider button: its words are never cut.
    const auto* signIn =
        buttonWith(s.screens, "Mit Ihrem Konto anmelden und diesen Computer freigeben");
    REQUIRE(signIn != nullptr);
    CHECK(signIn->getWidth() >= const_cast<juce::TextButton*>(signIn)->getBestWidthForHeight(28));
    fitsAndSnapshot(s.screens, "german");
    s.screens.setText(nullptr);
    CHECK(buttonWith(s.screens, "Activate") != nullptr);
}

TEST_CASE("branding: the fields' hints and a notice in the plugin's words", "[branding][screens]") {
    FakeClock server{kNow};
    FakeClock machine{kNow};
    FakeApi api{server};
    auto& lic = api.addLicense("SERIAL-1");
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, machine, api); });
    ActivationComponent screens(controller);
    screens.setSize(520, 500);
    screens.setText(std::make_shared<const ScreenText>(ScreenText::Overrides{
        {"field.serial", "Seriennummer"},
        {"notice.changed", juce::String::fromUTF8("Ihre Lizenz hat sich geändert: {headline}.")}}));
    const auto field = [&](const juce::String& hint) {
        for (auto* child : screens.getChildren()) {
            if (auto* e = dynamic_cast<juce::TextEditor*>(child);
                e && e->getTextToShowWhenEmpty() == hint) {
                return true;
            }
        }
        return false;
    };
    CHECK(field("Seriennummer"));
    controller.start();
    controller.activate("SERIAL-1");
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Licensed; }));
    lic.code = "REVOKED";
    controller.checkNow();
    const auto notice = [&]() -> juce::String {
        for (auto* child : screens.getChildren()) {
            if (auto* l = dynamic_cast<juce::Label*>(child);
                l &&
                (l->getText().contains("Lizenz") || l->getText().contains("licence changed"))) {
                return l->getText();
            }
        }
        return {};
    };
    REQUIRE(waitFor([&] { return notice().isNotEmpty(); }));
    CHECK(notice().startsWith(juce::String::fromUTF8("Ihre Lizenz hat sich geändert: ")));
    // A new language reaches the notice already on screen.
    screens.setText(nullptr);
    CHECK(notice().startsWith("Your licence changed: "));
}

// The beta toggle is as wide as its words from the first layout on.
TEST_CASE("branding: a long toggle label fits at the first layout", "[branding][screens]") {
    FakeClock server{kNow};
    FakeClock machine{kNow};
    FakeApi api{server};
    api.addLicense("SERIAL-1");
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, machine, api); });
    controller.start();
    controller.activate("SERIAL-1");
    REQUIRE(waitFor([&] { return controller.view().snapshot.state == LicenseState::Licensed; }));
    REQUIRE(waitFor([&] { return !controller.view().busy; }));
    const juce::String label =
        "Mir auch Vorabversionen zum Ausprobieren anbieten, sobald welche erscheinen";
    ActivationComponent screens(controller);
    screens.setText(
        std::make_shared<const ScreenText>(ScreenText::Overrides{{"button.beta", label}}));
    screens.setSize(520, 500);
    int found = 0;
    for (auto* child : screens.getChildren()) {
        if (auto* t = dynamic_cast<juce::ToggleButton*>(child); t != nullptr && t->isVisible()) {
            CHECK(t->getButtonText() == label); // the beta toggle: the trial's news box is hidden
            // Its words wrap to the room beside the Updates title, none cut off.
            CHECK(t->getWidth() >= 250);
            CHECK(t->getRight() <= screens.getWidth() - 24);
            ++found;
        }
    }
    CHECK(found == 1);
}

namespace {
/// The Powered by line's parts, in reading order: the words before, the link, the words after.
struct Badge {
    juce::Label* before = nullptr;
    afterglow::juce_adapter::PoweredByLink* link = nullptr;
    juce::Label* after = nullptr;
};
Badge badge(juce::Component& screens) {
    Badge b;
    const auto children = screens.getChildren();
    for (int i = 0; i < children.size(); ++i) {
        if (auto* link = dynamic_cast<afterglow::juce_adapter::PoweredByLink*>(children[i])) {
            b.link = link;
            b.before = dynamic_cast<juce::Label*>(children[i - 1]);
            b.after = dynamic_cast<juce::Label*>(children[i + 1]);
        }
    }
    return b;
}
} // namespace

// At the foot, opposite Copy diagnostics, quiet; "Afterglow" opens the website through the
// screens' page opener.
TEST_CASE("branding: Powered by Afterglow, linked, on unless switched off", "[branding][screens]") {
    Screen s;
    juce::String opened;
    s.screens.setPageOpener([&](const juce::String& url) { opened = url; });
    const Badge b = badge(s.screens);
    REQUIRE(b.link != nullptr);
    REQUIRE(b.before != nullptr);
    REQUIRE(b.after != nullptr);
    CHECK(b.before->getText() == "Powered by ");
    CHECK(b.link->getButtonText() == "Afterglow");
    CHECK(b.after->getText().isEmpty());
    CHECK(b.link->isVisible());
    // One line at the foot: the link ends at the right margin, beside the words, clear of
    // Copy diagnostics.
    const auto* copy = buttonWith(s.screens, "Copy diagnostics");
    REQUIRE(copy != nullptr);
    CHECK(b.link->getY() == copy->getY());
    // Its words end at the column's edge; the link's hit area reaches 4 pixels past it.
    CHECK(b.link->getRight() == buttonWith(s.screens, "Activate")->getRight() + 4);
    CHECK(b.before->getRight() == b.link->getX());
    CHECK(b.before->getX() > copy->getRight());
    CHECK(b.before->getWidth() > 0);
    // The words in the secondary text; the name in Afterglow's amber, made to read at 4.5:1,
    // brightening toward the text when lit.
    const auto theme = afterglow::juce_adapter::themeFor(Branding{});
    CHECK(b.before->findColour(juce::Label::textColourId) == theme.text2);
    CHECK(b.link->findColour(juce::HyperlinkButton::textColourId) == theme.link);
    CHECK(afterglow::juce_adapter::contrastRatio(theme.link, theme.bg) >= 4.5);
    fitsAndSnapshot(s.screens, "powered-by");
    // Under the pointer: the screen's text colour, underlined, on the dark theme too.
    // Drawn four times over: at 13 px a stroke may cover no whole pixel (Windows, Linux), and
    // only a covered pixel shows the colour itself rather than a blend with transparency.
    const auto ink = [&](bool over) {
        constexpr int scale = 4;
        // In software: on Windows a default image is Direct2D's, which draws text its own way.
        juce::Image image(juce::Image::ARGB, b.link->getWidth() * scale,
                          b.link->getHeight() * scale, true, juce::SoftwareImageType());
        juce::Graphics g(image);
        g.addTransform(juce::AffineTransform::scale(static_cast<float>(scale)));
        b.link->paintButton(g, over, false);
        // The colour most covered pixels share: a renderer may round a few a step apart.
        std::map<juce::uint32, int> counts;
        for (int y = 0; y < image.getHeight(); ++y) {
            for (int x = 0; x < image.getWidth(); ++x) {
                const auto c = image.getPixelAt(x, y);
                if (c.getAlpha() == 255) {
                    ++counts[c.getARGB()];
                }
            }
        }
        const auto most =
            std::max_element(counts.begin(), counts.end(),
                             [](const auto& x, const auto& y) { return x.second < y.second; });
        return most == counts.end() ? juce::Colour() : juce::Colour(most->first);
    };
    CHECK(ink(false) == theme.link);
    CHECK(ink(true) == theme.link.interpolatedWith(theme.text, 0.5F));
    b.link->triggerClick();
    REQUIRE(waitFor([&] { return opened.isNotEmpty(); }));
    CHECK(opened == "https://afterglow.audio");

    Branding off;
    off.poweredBy = false;
    s.screens.setBranding(off);
    CHECK_FALSE(b.link->isVisible());
    CHECK_FALSE(b.before->isVisible());
}

// A translation may put the name anywhere in its sentence; the name itself stays.
TEST_CASE("branding: Powered by in another word order", "[branding][screens]") {
    Screen s;
    s.screens.setText(std::make_shared<const ScreenText>(
        ScreenText::Overrides{{"badge.powered_by", "Licensed with {afterglow} inside"}}));
    const Badge b = badge(s.screens);
    REQUIRE(b.link != nullptr);
    CHECK(b.before->getText() == "Licensed with ");
    CHECK(b.link->getButtonText() == "Afterglow");
    CHECK(b.after->getText() == " inside");
    CHECK(b.after->getRight() == buttonWith(s.screens, "Activate")->getRight() + 4);
    CHECK(b.link->getRight() == b.after->getX());
    CHECK(b.before->getRight() == b.link->getX());
    // Without the name, it isn't the line: refused, and English shows.
    CHECK_FALSE(ScreenText({{"badge.powered_by", "Lizenziert"}}).problems().isEmpty());
}
