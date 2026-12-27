// The licence window as drawn: its words read on what is really behind them, each state has its
// own light, a colour the plugin changes is drawn flat, and the window's motion ends in place.
#include "juce_harness.hpp"
#include "screen_probe.hpp"

#include <catch2/catch_test_macros.hpp>
#include <string>
#include <vector>

using namespace afterglow::juce_adapter;
using afterglow::juce_adapter::detail::ConfirmSheet;
using afterglow::juce_adapter::detail::Meter;
using afterglow::juce_adapter::detail::ScreenLabel;
using afterglow::juce_adapter::detail::WindowOpening;
using afterglow::test::visible;
using afterglow::test::waitFor;

namespace {

struct Words {
    juce::String text;
    juce::Rectangle<int> area;
    juce::Colour colour;
};

/// The words c shows, with their colour, and c drawn without them.
juce::Image withoutWords(juce::Component& window, juce::Component& c, std::vector<Words>& words) {
    const Theme& t = afterglow::juce_adapter::detail::themeOf(c);
    for (auto* l : visible<ScreenLabel>(c)) {
        words.push_back({l->getText(), window.getLocalArea(l, l->getLocalBounds()),
                         l->findColour(juce::Label::textColourId)});
        l->setColour(juce::Label::textColourId, juce::Colours::transparentBlack);
    }
    for (auto* b : visible<juce::TextButton>(c)) {
        const auto role = buttonRole(*b);
        if (role == ButtonRole::Link || !b->isEnabled()) {
            continue; // a link stands where the labels beside it do
        }
        words.push_back({b->getButtonText(),
                         window.getLocalArea(b, b->getLocalBounds().reduced(8, 6)),
                         role == ButtonRole::Primary        ? t.onAccent
                         : role == ButtonRole::DangerFilled ? t.onDanger
                         : role == ButtonRole::Danger       ? t.bad.fg
                                                            : t.text});
        b->setButtonText({});
        setButtonIcon(*b, Icon::None);
        setButtonBusy(*b, false);
    }
    return juce::SoftwareImageType().convert(
        window.createComponentSnapshot(window.getLocalBounds(), true, 1.0F));
}

/// The lowest contrast of words anywhere on what is behind them.
double lowest(const juce::Image& behind, const Words& w) {
    double least = 21.0;
    const auto area = w.area.getIntersection(behind.getBounds());
    for (int y = area.getY(); y < area.getBottom(); y += 2) {
        for (int x = area.getX(); x < area.getRight(); x += 5) {
            const auto under = behind.getPixelAt(x, y);
            least = std::min(least, contrastRatio(under.overlaidWith(w.colour), under));
        }
    }
    return least;
}

/// One state of the window at its default size, handed to check.
void inState(const juce::String& wanted, const Branding& b,
             const std::function<void(ActivationComponent&)>& check) {
    ScreenPreviewOptions o;
    o.sizes = {{520, 500}};
    bool seen = false;
    forEachScreenState(b, o, [&](const juce::String& state, ActivationComponent& s) {
        if (state == wanted) {
            seen = true;
            check(s);
        }
    });
    REQUIRE(seen);
}

juce::Colour cornerPixel(const juce::String& state, const Branding& b) {
    juce::Colour at;
    inState(state, b, [&at](ActivationComponent& s) {
        at = s.createComponentSnapshot({0, 0, 8, 8}, true, 1.0F).getPixelAt(4, 4);
    });
    return at;
}

} // namespace

TEST_CASE("drawn: the words read on what is behind them, in every state", "[screens][theme]") {
    struct Look {
        const char* name;
        Branding::Appearance appearance;
        std::optional<juce::Colour> accent, background;
    };
    const Look looks[] = {
        {"dark", Branding::Appearance::Dark, {}, {}},
        {"light", Branding::Appearance::Light, {}, {}},
        {"loud on dark", Branding::Appearance::Dark, juce::Colour(0xFFFF00FF), {}},
        {"loud on light", Branding::Appearance::Light, juce::Colour(0xFFFFE600), {}},
        {"gold on slate", {}, juce::Colour(0xFFC9A96E), juce::Colour(0xFF1C2127)},
        {"a mid-toned background", {}, juce::Colour(0xFF3E63DD), juce::Colour(0xFF5A6470)},
    };
    for (const auto& look : looks) {
        Branding b;
        b.appearance = look.appearance;
        b.accent = look.accent;
        b.background = look.background;
        b.trialIncludes = {"Every effect"};
        ScreenPreviewOptions o;
        o.sizes = {{520, 500}};
        forEachScreenState(b, o, [&look](const juce::String& state, ActivationComponent& s) {
            std::vector<Words> words;
            const auto sheets = visible<ConfirmSheet>(s);
            const auto behind = withoutWords(
                s, sheets.empty() ? static_cast<juce::Component&>(s) : *sheets.front(), words);
            CHECK(words.size() >= 3);
            for (const auto& w : words) {
                INFO(look.name << ", " << state << ": " << w.text);
                CHECK(lowest(behind, w) >= 4.5);
            }
        });
    }
}

// The light says the state before a word is read: warm while nothing is activated, then the
// tone of the state's badge.
TEST_CASE("drawn: each state's light", "[screens][theme]") {
    Branding b;
    b.appearance = Branding::Appearance::Dark;
    const auto none = cornerPixel("unlicensed", b);
    const auto ok = cornerPixel("licensed", b);
    const auto info = cornerPixel("trial", b);
    const auto bad = cornerPixel("revoked", b);
    CHECK(none.getRed() > none.getGreen() + 15);
    CHECK(ok.getGreen() > ok.getRed() + 15);
    CHECK(info.getBlue() > info.getRed() + 15);
    CHECK(bad.getRed() > bad.getGreen() + 15);
    CHECK(cornerPixel("sign-in", b).getBlue() > none.getBlue());
    // Checking changes the badge, not the light: the window doesn't flash.
    CHECK(cornerPixel("activating", b) == none);
    b.adjustTheme = [](Theme& t) { // and a plugin can put it out
        t.light = {};
        t.cornerLight = juce::Colour();
    };
    CHECK(cornerPixel("unlicensed", b) == themeFor(b).bg);
}

// A colour the plugin sets is its own: the glass made for the theme's isn't laid over it.
TEST_CASE("drawn: a plugin's own colour is flat", "[screens][theme]") {
    const juce::Colour own(0xFF203A5C);
    Branding b;
    b.appearance = Branding::Appearance::Dark;
    b.adjustTheme = [own](Theme& t) { t.surface = own; };
    inState("licensed", b, [own](ActivationComponent& s) {
        const auto image = s.createComponentSnapshot(s.getLocalBounds(), true, 1.0F);
        CHECK(image.getPixelAt(s.getWidth() - 40, 100) == own); // in the card, clear of its words
        CHECK(image.getPixelAt(s.getWidth() - 40, 195) == own);
    });
}

// The confirm sheet: a plugin's own colour for it, its own panel's, or the theme's.
TEST_CASE("theme: a plugin's sheet and surface", "[theme]") {
    const juce::Colour own(0xFF3A6EA5), other(0xFF224466);
    Branding b;
    b.adjustTheme = [own](Theme& t) { t.surface = own; };
    CHECK(themeFor(b).sheet == own);
    b.adjustTheme = [own, other](Theme& t) { t.surface = own, t.sheet = other; };
    CHECK(themeFor(b).sheet == other);
    b.adjustTheme = [other](Theme& t) { t.sheet = other; };
    CHECK(themeFor(b).sheet == other);
    b.adjustTheme = [](Theme& t) { t.radii.control = 3; };
    CHECK(juce::roundToInt(themeFor(b).radii.smallControl) == 3); // small buttons too
    b.adjustTheme = [](Theme& t) { t.radii.control = 3, t.radii.smallControl = 2; };
    CHECK(juce::roundToInt(themeFor(b).radii.smallControl) == 2);
}

// SDK 0.9.1's palette: its main button's three colours as given, drawn flat.
TEST_CASE("theme: a palette's button colours are drawn as given", "[theme]") {
    namespace detail = afterglow::juce_adapter::detail;
    for (const auto& p : {skin::kDark, skin::kLight}) {
        const SkinLookAndFeel look(p);
        const Theme& t = look.theme();
        CHECK(t.accent == juce::Colour(p.primary));
        CHECK(t.accentHover == juce::Colour(p.primaryHover));
        CHECK(t.accentPress == juce::Colour(p.primaryActive));
        CHECK_FALSE(detail::isGlass(t.accent, t.accentGlass));
        CHECK(t.sheet == juce::Colour(p.surface));
    }
}

// Grey enough that neither ink has much to spare: the panels give up their glass for the words.
TEST_CASE("theme: words read on every mid-toned background", "[theme]") {
    for (int grey = 0x50; grey <= 0xB0; ++grey) {
        for (const int blue : {0, 5, 20}) {
            Branding b;
            b.background = juce::Colour::fromRGB(static_cast<juce::uint8>(grey),
                                                 static_cast<juce::uint8>(grey),
                                                 static_cast<juce::uint8>(grey + blue));
            for (const auto& issue : afterglow::juce_adapter::contrastIssues(b)) {
                INFO(b.background->toString() << ": " << issue.what << " " << issue.ratio);
                CHECK(issue.needed < 4.0); // words read; an outline may be faint
            }
        }
    }
}

// Colours the glass stands in front of, changed alone: they show, under the pointer too.
TEST_CASE("theme: a plugin's hover, outline and light are kept", "[theme]") {
    const juce::Colour own(0xFF3A6EA5);
    Branding b;
    b.appearance = Branding::Appearance::Dark;
    b.adjustTheme = [own](Theme& t) { t.accentHover = own; };
    CHECK_FALSE(
        afterglow::juce_adapter::detail::isGlass(themeFor(b).accent, themeFor(b).accentGlass));
    CHECK(themeFor(b).accentHover == own);
    b.adjustTheme = [own](Theme& t) { t.divider = own; };
    CHECK(themeFor(b).surfaceGlass.rimTop == own);
    CHECK(themeFor(b).surfaceGlass.rimBottom == own);
    b.adjustTheme = [own](Theme& t) { // glass of the plugin's own is left alone
        t.accent = t.accentGlass.of = own;
        t.accentGlass.top = t.accentHover = own.brighter();
    };
    CHECK(afterglow::juce_adapter::detail::isGlass(themeFor(b).accent, themeFor(b).accentGlass));
    // As strong a light as there is stays a mix of the two colours.
    b.adjustTheme = [](Theme& t) { t.light = juce::Colours::white; };
    b.appearance = Branding::Appearance::Light;
    const Theme bright = themeFor(b);
    CHECK(afterglow::juce_adapter::detail::litGround(bright, bright.light).getBrightness() >=
          0.95F);
}

TEST_CASE("drawn: a download has a bar, Cancel beside it", "[screens][update]") {
    forEachScreenState(
        Branding{}, ScreenPreviewOptions{}, [](const juce::String& state, ActivationComponent& s) {
            INFO(state << " at " << s.getWidth());
            const auto bars = visible<Meter>(s);
            REQUIRE(bars.size() == (state == "downloading" ? 1U : 0U));
            if (bars.empty()) {
                return;
            }
            const auto cancel = afterglow::test::button(s, "Cancel").getBounds();
            CHECK(bars.front()->getRight() < cancel.getX());
            CHECK(bars.front()->getBottom() <= cancel.getBottom());
            const auto image =
                bars.front()->createComponentSnapshot(bars.front()->getLocalBounds(), true, 1.0F);
            const int middle = image.getHeight() / 2; // 42% is here
            CHECK(image.getPixelAt(image.getWidth() * 38 / 100, middle).getBrightness() > 0.5F);
            CHECK(image.getPixelAt(image.getWidth() * 46 / 100, middle).getBrightness() < 0.5F);
        });
}

TEST_CASE("drawn: the opening ends with the content in place", "[screens]") {
    juce::Component content;
    content.setSize(100, 100);
    const auto inPlace = [&content] {
        return content.getAlpha() >= 1.0F && !content.isTransformed();
    };
    WindowOpening opening(content);
    opening.play();
    if (afterglow::juce_adapter::detail::prefersReducedMotion()) {
        CHECK(inPlace());
        CHECK_FALSE(opening.isPlaying());
        return;
    }
    CHECK(opening.isPlaying());
    CHECK_FALSE(inPlace());
    REQUIRE(waitFor([&opening] { return !opening.isPlaying(); }));
    CHECK(inPlace());
    opening.play(); // closed half way: nothing left see-through for the next time
    opening.finish();
    CHECK(inPlace());
    CHECK_FALSE(opening.isPlaying());
}

// At the smallest size every state keeps what it offers: the beta box too, in the longest one.
TEST_CASE("drawn: no seat free keeps Updates at the smallest size", "[screens][update]") {
    ScreenPreviewOptions o;
    o.sizes = {{440, 380}};
    forEachScreenState(Branding{}, o, [](const juce::String& state, ActivationComponent& s) {
        if (state == "no-seat" || state == "seat-given-back") {
            INFO(state);
            CHECK(visible<juce::ToggleButton>(s).size() == 1);
        }
    });
}
