// A plugin's full colour scheme on the screens, and the window's sizes: every colour the
// screens draw comes from the scheme, and every screen fits the window's smallest and largest.
#include "juce_harness.hpp"
#include "screen_probe.hpp"

#include <catch2/catch_test_macros.hpp>
#include <functional>
#include <set>

using afterglow::LicenseState;
using afterglow::juce_adapter::ActivationComponent;
using afterglow::juce_adapter::ActivationWindow;
using afterglow::juce_adapter::Branding;
using afterglow::juce_adapter::LicenseController;
using afterglow::juce_adapter::Theme;
using afterglow::juce_adapter::themeFor;
using namespace afterglow::test;

namespace {
constexpr std::int64_t kNow = 1'795'780'800;

/// A scheme of colours found in no theme, so a colour left over from one shows.
Branding schemed() {
    Branding b;
    b.appearance = Branding::Appearance::Light;
    b.accent = juce::Colour(0xFF3B82F6); // overridden by colours.accent
    auto& c = b.colours;
    c.background = juce::Colour(0xFF102030);
    c.surface = juce::Colour(0xFF203040);
    c.field = juce::Colour(0xFF304050);
    c.text = juce::Colour(0xFFF0E0D0);
    c.mutedText = juce::Colour(0xFFA09080);
    c.accent = juce::Colour(0xFFE04080);
    c.accentText = juce::Colour(0xFF000010);
    c.border = juce::Colour(0xFF607080);
    c.error = juce::Colour(0xFFFF2020);
    c.warning = juce::Colour(0xFFFFD020);
    c.link = juce::Colour(0xFF20D0FF);
    b.trialIncludes = {"Every preset"};
    return b;
}

/// Every colour the scheme lets the screens draw: its own, and those derived from them.
std::set<juce::uint32> allowed(const Branding& b) {
    const Theme t = themeFor(b);
    std::set<juce::uint32> out{0}; // transparent: a label's background
    for (const juce::Colour c :
         {t.bg, t.raised, t.field, t.text, t.text2, t.placeholder, t.accent, t.focus, t.onAccent,
          t.border, t.bad.fg, t.warn.fg, t.link, t.accent.withAlpha(0.35F)}) {
        out.insert(c.getARGB());
    }
    return out;
}

/// The colour IDs each kind of part draws with.
std::vector<int> colourIds(juce::Component* c) {
    if (dynamic_cast<afterglow::juce_adapter::PoweredByLink*>(c) != nullptr) {
        return {juce::HyperlinkButton::textColourId};
    }
    if (dynamic_cast<juce::ToggleButton*>(c) != nullptr) {
        return {juce::ToggleButton::textColourId, juce::ToggleButton::tickColourId,
                juce::ToggleButton::tickDisabledColourId};
    }
    if (dynamic_cast<juce::TextButton*>(c) != nullptr) {
        return {juce::TextButton::buttonColourId, juce::TextButton::buttonOnColourId,
                juce::TextButton::textColourOffId, juce::TextButton::textColourOnId};
    }
    if (dynamic_cast<juce::TextEditor*>(c) != nullptr) {
        return {juce::TextEditor::backgroundColourId, juce::TextEditor::textColourId,
                juce::TextEditor::outlineColourId,    juce::TextEditor::focusedOutlineColourId,
                juce::TextEditor::highlightColourId,  juce::CaretComponent::caretColourId};
    }
    if (dynamic_cast<juce::Label*>(c) != nullptr) {
        return {juce::Label::textColourId, juce::Label::backgroundColourId};
    }
    return {};
}

/// Each visible part's colours that are not the scheme's, by name.
std::vector<juce::String> foreignColours(juce::Component& screens, const Branding& b) {
    const auto ok = allowed(b);
    std::vector<juce::String> out;
    if (ok.count(screens.findColour(juce::ResizableWindow::backgroundColourId).getARGB()) == 0) {
        out.push_back("the background");
    }
    for (auto* child : screens.getChildren()) {
        if (!child->isVisible()) {
            continue;
        }
        for (const int id : colourIds(child)) {
            if (const auto colour = child->findColour(id); ok.count(colour.getARGB()) == 0) {
                out.push_back(child->getName() + " " + juce::String::toHexString(id) + " is " +
                              colour.toDisplayString(true));
            }
        }
    }
    return out;
}

/// The screens on an unlicensed controller with a trial and a buy link, and SERIAL-1 on sale.
struct Rig {
    FakeClock server{kNow};
    FakeClock machine{kNow};
    FakeApi api{server};
    bool floating = false;
    LicenseController controller{[this] {
        auto b = std::make_unique<FakeBackend>(api, machine, api);
        b->buy = "https://shop.example.com/meridian";
        return b;
    }};
    ActivationComponent screens{controller};

    Rig(int width, int height) {
        api.addLicense("SERIAL-1");
        api.addLicense("FLOAT-1", true);
        screens.setSize(width, height);
        controller.start();
        REQUIRE(
            waitFor([&] { return controller.view().snapshot.state == LicenseState::Unlicensed; }));
        REQUIRE(waitFor([&] { return visibleButtonTexts(screens).count("Activate") == 1; }));
    }
    void activate(const juce::String& serial, LicenseState want) {
        controller.activate(serial);
        REQUIRE(waitFor([&] { return controller.view().snapshot.state == want; }));
        REQUIRE(waitFor([&] { return !controller.view().busy; }));
        REQUIRE(waitFor([&] { return visibleButtonTexts(screens).count("Activate") == 0; }));
    }
};

/// The colour the window's Powered by link is drawn in under the pointer: its underline's.
juce::Colour litLink(const Branding& b) {
    Rig r(ActivationWindow::kWidth, ActivationWindow::kHeight);
    r.screens.setBranding(b);
    for (auto* child : r.screens.getChildren()) {
        if (auto* link = dynamic_cast<afterglow::juce_adapter::PoweredByLink*>(child)) {
            juce::Image image(juce::Image::ARGB, link->getWidth(), link->getHeight(), true,
                              juce::SoftwareImageType());
            {
                juce::Graphics g(image);
                link->paintButton(g, true, false);
            }
            for (int y = image.getHeight() - 1; y >= 0; --y) {
                if (const auto c = image.getPixelAt(image.getWidth() / 2, y); c.isOpaque()) {
                    return c;
                }
            }
        }
    }
    return {};
}

juce::TextEditor* field(juce::Component& c, const juce::String& hintStart) {
    for (auto* child : c.getChildren()) {
        if (auto* e = dynamic_cast<juce::TextEditor*>(child);
            e != nullptr && e->getTextToShowWhenEmpty().startsWith(hintStart)) {
            return e;
        }
    }
    return nullptr;
}

} // namespace

TEST_CASE("look: a full scheme takes every slot", "[branding]") {
    const Branding b = schemed();
    const Theme t = themeFor(b);
    const auto& c = b.colours;
    CHECK(t.bg == *c.background);
    CHECK(t.raised == *c.surface);
    CHECK(t.field == *c.field);
    CHECK(t.text == *c.text);
    CHECK(t.text2 == *c.mutedText);
    CHECK(t.accent == *c.accent); // as given, not derived from b.accent
    CHECK(t.focus == *c.accent);  // the ring in the accent as given
    CHECK(t.onAccent == *c.accentText);
    CHECK(t.border == *c.border);
    CHECK(t.bad.fg == *c.error);
    CHECK(t.warn.fg == *c.warning);
    CHECK(t.link == *c.link);
    CHECK(litLink(b) == c.link->interpolatedWith(*c.text, 0.5F));
}

TEST_CASE("look: an accent without its text gets black or white", "[branding]") {
    Branding b;
    b.colours.accent = juce::Colour(0xFFFFE066); // light: black reads on it
    CHECK(themeFor(b).onAccent == b.colours.accent->contrasting(1.0F));
    b.colours.accent = juce::Colour(0xFF101060); // dark: white
    CHECK(themeFor(b).onAccent == b.colours.accent->contrasting(1.0F));
    // Without a scheme of its own the link is the accent's, moving toward the text when lit.
    Branding tinted;
    tinted.accent = juce::Colour(0xFFFFB955);
    const Theme t = themeFor(tinted);
    REQUIRE(t.link != t.text);
    CHECK(litLink(tinted) == t.link.interpolatedWith(t.text, 0.5F));
}

// Nothing to recolour after the fact: each part of each screen draws in the scheme's colours,
// the Powered by link and the labels the screens colour themselves among them, and nothing
// on the drawn screen keeps the theme's or JUCE's own colours.
TEST_CASE("look: every colour on the screens comes from the scheme", "[branding][screens]") {
    Rig r(ActivationWindow::kWidth, ActivationWindow::kHeight);
    const Branding b = schemed();
    r.screens.setBranding(b);
    const auto check = [&](const char* screen) {
        INFO(screen);
        for (const auto& f : foreignColours(r.screens, b)) {
            UNSCOPED_INFO(f);
        }
        CHECK(foreignColours(r.screens, b).empty());
        // On the drawn screen: no pixel in a colour the scheme replaced.
        const auto image =
            r.screens.createComponentSnapshot(r.screens.getLocalBounds(), true, 1.0F);
        // Mapped once: on Windows a snapshot may be Direct2D's, where every getPixelAt copies
        // the whole image back from the GPU, and a screen's worth of them outlasts the test.
        const juce::Image::BitmapData pixels(image, juce::Image::BitmapData::readOnly);
        std::set<juce::uint32> stale;
        for (const auto lightness : {Branding::Appearance::Dark, Branding::Appearance::Light}) {
            const Theme t = afterglow::juce_adapter::deriveTheme(lightness, b.accent);
            for (const juce::Colour c : {t.bg, t.raised, t.field, t.text, t.text2, t.placeholder,
                                         t.border, t.accent, t.link, t.warn.fg, t.bad.fg}) {
                stale.insert(c.getARGB());
            }
        }
        int strays = 0;
        for (int y = 0; y < image.getHeight(); ++y) {
            for (int x = 0; x < image.getWidth(); ++x) {
                strays += stale.count(pixels.getPixelColour(x, y).getARGB()) > 0 ? 1 : 0;
            }
        }
        CHECK(strays == 0);
        // The serial field's placeholder is drawn in the muted text, not JUCE's grey.
        const auto* serial = field(r.screens, "Serial");
        if (serial == nullptr || !serial->isVisible() || serial->getText().isNotEmpty()) {
            return;
        }
        int muted = 0;
        for (int y = serial->getY(); y < serial->getBottom(); ++y) {
            for (int x = serial->getX(); x < serial->getRight(); ++x) {
                muted += pixels.getPixelColour(x, y) == *b.colours.mutedText ? 1 : 0;
            }
        }
        CHECK(muted > 10);
    };
    check("unlicensed");
    int links = 0;
    for (auto* child : r.screens.getChildren()) {
        if (auto* l = dynamic_cast<afterglow::juce_adapter::PoweredByLink*>(child)) {
            ++links;
            CHECK(l->findColour(juce::HyperlinkButton::textColourId) == *b.colours.link);
        }
    }
    CHECK(links == 1); // the scheme's link colour, not the muted words around it
    auto* email = field(r.screens, "Email");
    REQUIRE(email != nullptr);
    email->setText("zoe@example.com", true); // the news box shows
    check("trial with its news box");
    r.controller.activate("NOPE");
    REQUIRE(waitFor([&] { return shows(r.screens, "That serial"); }));
    bool errorShown = false;
    for (auto* child : r.screens.getChildren()) {
        if (auto* l = dynamic_cast<juce::Label*>(child);
            l && l->getText().startsWith("That serial")) {
            errorShown = l->findColour(juce::Label::textColourId) == *b.colours.error;
        }
    }
    CHECK(errorShown); // a refusal in the error colour
    check("a refused serial");
    r.activate("SERIAL-1", LicenseState::Licensed);
    check("licensed, with its beta box");
    r.controller.checkNow();
    REQUIRE(waitFor([&] { return shows(r.screens, "Checked with the licence server"); }));
    bool mutedAgain = false;
    for (auto* child : r.screens.getChildren()) {
        if (auto* l = dynamic_cast<juce::Label*>(child); l && l->getText().startsWith("Checked")) {
            mutedAgain = l->findColour(juce::Label::textColourId) == *b.colours.mutedText;
        }
    }
    CHECK(mutedAgain); // a success is muted, as before
}

TEST_CASE("look: the window resizes within its limits, in the plugin's colours", "[screens]") {
    FakeClock server{kNow};
    FakeClock machine{kNow};
    FakeApi api{server};
    LicenseController controller([&] { return std::make_unique<FakeBackend>(api, machine, api); });
    ActivationWindow window(controller, "Demo licence");
    CHECK(window.isResizable());
    // The limits are the screens': the window's own include whatever frame the system reports
    // (Windows reports its title bar and borders even while the window is hidden).
    auto* limits = window.getConstrainer();
    REQUIRE(limits != nullptr);
    CHECK(limits->getMaximumWidth() - limits->getMinimumWidth() ==
          ActivationWindow::kMaxWidth - ActivationWindow::kMinWidth);
    CHECK(limits->getMaximumHeight() - limits->getMinimumHeight() ==
          ActivationWindow::kMaxHeight - ActivationWindow::kMinHeight);
    window.setScreenSize(600, 500); // the plugin's own choice
    CHECK(window.screens().getBounds().getWidth() == 600);
    CHECK(window.screens().getHeight() == 500);
    window.setScreenSize(10, 10);
    CHECK(window.screens().getWidth() == ActivationWindow::kMinWidth);
    CHECK(window.screens().getHeight() == ActivationWindow::kMinHeight);
    window.setScreenSize(5000, 5000);
    CHECK(window.screens().getWidth() == ActivationWindow::kMaxWidth);
    CHECK(window.screens().getHeight() == ActivationWindow::kMaxHeight);
    const Branding b = schemed();
    window.setBranding(b);
    CHECK(window.getBackgroundColour() == *b.colours.background);
    CHECK(window.screens().findColour(juce::ResizableWindow::backgroundColourId) ==
          *b.colours.background);
}

// The customer may make the window as small or as large as its limits: every screen fits both,
// nothing outside, overlapping or narrower than its words.
TEST_CASE("look: every screen fits the window's smallest and largest", "[screens]") {
    for (const auto& [w, h, name] :
         {std::tuple{ActivationWindow::kMinWidth, ActivationWindow::kMinHeight, "smallest"},
          std::tuple{ActivationWindow::kMaxWidth, ActivationWindow::kMaxHeight, "largest"}}) {
        INFO(name);
        {
            Rig r(w, h);
            Branding b;
            b.trialIncludes = {"Every preset and effect", "Unlimited exports",
                               "Free updates for a year", "Email support"};
            r.screens.setBranding(b);
            field(r.screens, "Email")->setText("zoe@example.com", true);
            fitsAndSnapshot(r.screens, (juce::String("size-trial-") + name).toRawUTF8());
            r.controller.activate("NOPE");
            REQUIRE(waitFor([&] { return shows(r.screens, "That serial"); }));
            fitsAndSnapshot(r.screens, (juce::String("size-refused-") + name).toRawUTF8());
            r.activate("SERIAL-1", LicenseState::Licensed);
            fitsAndSnapshot(r.screens, (juce::String("size-licensed-") + name).toRawUTF8());
        }
        {
            Rig r(w, h);
            r.activate("FLOAT-1", LicenseState::FloatingLeased);
            fitsAndSnapshot(r.screens, (juce::String("size-floating-") + name).toRawUTF8());
        }
        {
            Rig r(w, h);
            r.controller.signInWithAccount();
            REQUIRE(waitFor([&] { return r.controller.view().signIn.has_value(); }));
            REQUIRE(waitFor([&] { return visibleButtonTexts(r.screens).count("Cancel") == 1; }));
            fitsAndSnapshot(r.screens, (juce::String("size-sign-in-") + name).toRawUTF8());
        }
        // Wide: the column stays centred at its widest, never a field the screen long.
        if (w > ActivationComponent::kMaxColumnWidth + 32) {
            Rig r(w, h);
            const auto* serial = field(r.screens, "Serial");
            REQUIRE(serial != nullptr);
            CHECK(serial->getX() >= (w - ActivationComponent::kMaxColumnWidth) / 2);
        }
    }
}
