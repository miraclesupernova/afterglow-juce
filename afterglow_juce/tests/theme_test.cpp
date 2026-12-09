// The theme: its tokens as the design gives them, derived from an accent and a background,
// changed token by token, and checked for contrast; and the window's practice with it: one
// primary, 32-pixel targets, the focus ring, Tab order, the confirm sheet's keys, the fonts.
#include "juce_harness.hpp"
#include "screen_probe.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <set>
#include <vector>

using afterglow::juce_adapter::ActivationComponent;
using afterglow::juce_adapter::Branding;
using afterglow::juce_adapter::ButtonRole;
using afterglow::juce_adapter::buttonRole;
using afterglow::juce_adapter::contrastIssues;
using afterglow::juce_adapter::contrastRatio;
using afterglow::juce_adapter::deriveTheme;
using afterglow::juce_adapter::forEachScreenState;
using afterglow::juce_adapter::ScreenPreviewOptions;
using afterglow::juce_adapter::SkinLookAndFeel;
using afterglow::juce_adapter::Theme;
using afterglow::juce_adapter::themeFor;
using afterglow::juce_adapter::themeIssues;

namespace {

/// The screens in one made-up state at one size, handed to check.
void inState(const char* wanted, const Branding& b, std::pair<int, int> size,
             const std::function<void(ActivationComponent&)>& check) {
    ScreenPreviewOptions o;
    o.sizes = {size};
    bool seen = false;
    forEachScreenState(b, o, [&](const juce::String& state, ActivationComponent& s) {
        if (state == wanted) {
            seen = true;
            check(s);
        }
    });
    REQUIRE(seen);
}

/// How far apart two colours are, channel by channel.
int distance(juce::Colour a, juce::Colour b) {
    return std::abs(a.getRed() - b.getRed()) + std::abs(a.getGreen() - b.getGreen()) +
           std::abs(a.getBlue() - b.getBlue());
}

juce::Colour hex(const char* s) {
    return juce::Colour(0xFF000000U | static_cast<juce::uint32>(std::stoul(s + 1, nullptr, 16)));
}

/// A token's name, its slot, and the design's value in the dark, light and gold-on-slate themes.
struct Token {
    const char* name;
    juce::Colour Theme::* slot;
    const char *dark, *light, *gold;
};

// clang-format off
const Token kTokens[] = {
    {"bg", &Theme::bg, "#161618", "#F6F6F7", "#1C2127"},
    {"surface", &Theme::surface, "#1D1D20", "#FFFFFF", "#232930"},
    {"raised", &Theme::raised, "#28282C", "#FFFFFF", "#2C333B"},
    {"field", &Theme::field, "#111113", "#FFFFFF", "#161A1F"},
    {"sunken", &Theme::sunken, "#111113", "#EDEDEF", "#161A1F"},
    {"divider", &Theme::divider, "#2e2e33", "#E3E3E6", "#353D46"},
    {"border", &Theme::border, "#74747C", "#8A8A93", "#7A8592"},
    {"text", &Theme::text, "#EDEDEF", "#18181B", "#EEF0F2"},
    {"text2", &Theme::text2, "#A6A6AF", "#5B5B63", "#AAB3BD"},
    {"placeholder", &Theme::placeholder, "#8E8E97", "#6E6E77", "#929CA7"},
    {"accent", &Theme::accent, "#EDEDEF", "#18181B", "#C9A96E"},
    {"on_accent", &Theme::onAccent, "#111113", "#FFFFFF", "#161A1F"},
    {"accent_text", &Theme::accentText, "#EDEDEF", "#18181B", "#C9A96E"},
    {"accent_edge", &Theme::accentEdge, "#EDEDEF", "#18181B", "#C9A96E"},
};
// clang-format on

template <typename T> std::vector<T*> visible(juce::Component& c) {
    std::vector<T*> out;
    for (auto* child : c.getChildren()) {
        if (auto* t = dynamic_cast<T*>(child); t != nullptr && t->isVisible()) {
            out.push_back(t);
        }
    }
    return out;
}

juce::String focusName(juce::Component* c) {
    if (auto* b = dynamic_cast<juce::Button*>(c)) {
        return b->getButtonText();
    }
    if (auto* e = dynamic_cast<juce::TextEditor*>(c)) {
        return e->getTitle();
    }
    return c->getTitle();
}

/// What Tab visits, in order, of what shows.
juce::StringArray tabOrder(juce::Component& s) {
    juce::StringArray order;
    const auto traverser = s.createKeyboardFocusTraverser();
    REQUIRE(traverser != nullptr);
    for (auto* c : traverser->getAllComponents(&s)) {
        if (c->isVisible()) {
            order.add(focusName(c));
        }
    }
    return order;
}

} // namespace

TEST_CASE("contrast: ratios as WCAG 2.2 gives them", "[theme]") {
    struct Row {
        juce::uint32 a, b;
        double low, high;
    };
    const Row rows[] = {
        {0xFF000000, 0xFFFFFFFF, 20.99, 21.01}, // the most there is
        {0xFFFFFFFF, 0xFF000000, 20.99, 21.01}, // either way round
        {0xFF777777, 0xFF777777, 0.99, 1.01},   // none
        {0xFF767676, 0xFFFFFFFF, 4.53, 4.56},   // the lightest grey for text on white
        {0xFF777777, 0xFFFFFFFF, 4.46, 4.49},   // a step lighter: under 4.5
        {0xFF949494, 0xFFFFFFFF, 3.02, 3.05},   // a control's edge on white, just
    };
    for (const auto& r : rows) {
        const double ratio = contrastRatio(juce::Colour(r.a), juce::Colour(r.b));
        CHECK(ratio > r.low);
        CHECK(ratio < r.high);
    }
}

// The neutral themes are the design's tokens as they are; a plugin's (a gold accent on a blue
// slate) is derived from its two colours alone, within a step of rounding.
TEST_CASE("theme: the design's tokens, neutral and derived", "[theme]") {
    const Theme dark = deriveTheme(Branding::Appearance::dark);
    const Theme light = deriveTheme(Branding::Appearance::light);
    const Theme gold = deriveTheme(Branding::Appearance::dark, hex("#C9A96E"), hex("#1C2127"));
    for (const auto& token : kTokens) {
        INFO(token.name << ": gold " << (gold.*token.slot).toDisplayString(false) << " for "
                        << token.gold);
        CHECK(dark.*token.slot == hex(token.dark));
        CHECK(light.*token.slot == hex(token.light));
        CHECK(distance(gold.*token.slot, hex(token.gold)) <= 12); // derived, so near
    }
    CHECK(dark.dark);
    CHECK_FALSE(light.dark);
    CHECK(dark.controls.buttonHeight == 36);
    CHECK(dark.controls.smallButtonHeight == 32);
    CHECK(dark.controls.logo == 44);
    CHECK(static_cast<int>(dark.radii.control) == 8);
    CHECK(static_cast<int>(dark.radii.card) == 10);
    CHECK(dark.roomy.pad == 24);
    CHECK(dark.compact.pad == 20);
}

// A Theme made without deriving one draws: it is the neutral dark theme, not transparent black.
TEST_CASE("theme: Theme{} is the neutral dark theme", "[theme]") {
    const Theme made{};
    const Theme derived = deriveTheme(Branding::Appearance::dark);
    const auto colours = [](const Theme& t) {
        std::vector<juce::Colour> all = {t.bg,
                                         t.surface,
                                         t.raised,
                                         t.field,
                                         t.sunken,
                                         t.divider,
                                         t.border,
                                         t.text,
                                         t.text2,
                                         t.placeholder,
                                         t.accent,
                                         t.onAccent,
                                         t.accentHover,
                                         t.accentPress,
                                         t.accentText,
                                         t.accentEdge,
                                         t.onEdge,
                                         t.accentBg,
                                         t.focus,
                                         t.link,
                                         t.dangerFill,
                                         t.onDanger,
                                         t.scrim,
                                         t.logoBg,
                                         t.logoFg,
                                         t.buttonShadow.colour,
                                         t.sheetShadow.colour,
                                         t.segmentShadow.colour};
        for (const auto* tone : {&t.ok, &t.info, &t.warn, &t.bad}) {
            all.insert(all.end(), {tone->fg, tone->bg, tone->line});
        }
        return all;
    };
    const auto a = colours(made);
    const auto b = colours(derived);
    for (std::size_t i = 0; i < a.size(); ++i) {
        INFO("colour " << i);
        CHECK(a[i] == b[i]);
    }
    CHECK(made.dark);
    for (const auto s : {&Theme::buttonShadow, &Theme::sheetShadow, &Theme::segmentShadow}) {
        CHECK((made.*s).radius == (derived.*s).radius);
        CHECK((made.*s).offset == (derived.*s).offset);
    }
    CHECK(themeIssues(made).empty());
}

// The skin keeps the branding's typefaces and nothing else: a logo, a painter or a callback
// (and what it captured, the plugin's editor say) doesn't live on in it.
TEST_CASE("theme: the skin keeps the typefaces, not the branding", "[theme]") {
    auto held = std::make_shared<int>(0);
    std::unique_ptr<SkinLookAndFeel> skin;
    {
        Branding b;
        b.fonts.body.family = "Courier New";
        b.adjustTheme = [held](Theme&) {};
        b.paintBackground = [held](juce::Graphics&, juce::Rectangle<int>) {};
        skin = std::make_unique<SkinLookAndFeel>(b);
    }
    CHECK(held.use_count() == 1);
    CHECK(skin->fonts().body.family == "Courier New");
}

// The Powered by link without an accent: Afterglow's amber on dark, one moved to read on light.
TEST_CASE("theme: the Powered by link's amber", "[theme]") {
    CHECK(deriveTheme(Branding::Appearance::dark).link == hex("#FFC062"));
    const Theme light = deriveTheme(Branding::Appearance::light);
    CHECK(light.link != hex("#FFC062"));
    CHECK(contrastRatio(light.link, light.bg) >= 4.5);
    CHECK(contrastRatio(light.link, light.surface) >= 4.5);
    CHECK(light.link.getRed() > light.link.getBlue()); // still amber, not grey
    const Theme blue = deriveTheme(Branding::Appearance::dark, hex("#3E63DD"));
    CHECK(blue.link == blue.accentText);
}

// Any accent on either appearance gives a theme whose pairs all pass: the links and the ring
// move toward the text until they read.
TEST_CASE("theme: every accent passes on both appearances", "[theme]") {
    for (const char* accent : {"#3E63DD", "#30A46C", "#E5484D", "#8E4EC6", "#C9A96E", "#FFE066"}) {
        for (const auto a : {Branding::Appearance::dark, Branding::Appearance::light}) {
            const Theme t = deriveTheme(a, hex(accent));
            INFO(accent << (a == Branding::Appearance::dark ? " dark" : " light"));
            for (const auto& issue : themeIssues(t)) {
                UNSCOPED_INFO(issue.what << " " << issue.ratio);
            }
            CHECK(themeIssues(t).empty());
        }
    }
    for (const auto a : {Branding::Appearance::dark, Branding::Appearance::light}) {
        CHECK(themeIssues(deriveTheme(a)).empty());
    }
    CHECK(themeIssues(deriveTheme(Branding::Appearance::dark, hex("#C9A96E"), hex("#1C2127")))
              .empty());
}

// A background decides the words' lightness, whatever the appearance says: a light one gets
// dark words, a dark one light words, and both read.
TEST_CASE("theme: a background's lightness picks dark or light words", "[theme]") {
    for (const auto appearance :
         {Branding::Appearance::dark, Branding::Appearance::light, Branding::Appearance::system}) {
        Branding light;
        light.appearance = appearance;
        light.background = hex("#F4F1EA");
        INFO("appearance " << static_cast<int>(appearance));
        CHECK_FALSE(themeFor(light).dark);
        CHECK(themeFor(light).bg == hex("#F4F1EA"));
        for (const auto& i : contrastIssues(light)) {
            UNSCOPED_INFO(i.what << " " << i.ratio);
        }
        CHECK(contrastIssues(light).empty());
        Branding dark = light;
        dark.background = hex("#1C2127");
        CHECK(themeFor(dark).dark);
        CHECK(contrastIssues(dark).empty());
        Branding scheme; // 0.9.1's colours.background decides the same way
        scheme.appearance = appearance;
        scheme.colours.background = hex("#F4F1EA");
        CHECK_FALSE(themeFor(scheme).dark);
        CHECK(contrastIssues(scheme).empty());
    }
}

// adjustTheme reaches every token, after the scheme's colours: the window draws with what it
// leaves.
TEST_CASE("theme: a plugin changes single tokens", "[theme][screens]") {
    Branding b;
    b.accent = hex("#3E63DD");
    b.adjustTheme = [](Theme& t) {
        t.accent = hex("#FF0000");
        t.controls.buttonHeight = 40;
    };
    const Theme t = themeFor(b);
    CHECK(t.accent == hex("#FF0000"));
    CHECK(t.accentText == deriveTheme(b.appearance, b.accent).accentText); // the rest stays
    inState("unlicensed", b, {520, 500}, [](ActivationComponent& s) {
        auto& activate = afterglow::test::button(s, "Activate");
        CHECK(activate.getHeight() == 40);
        CHECK(s.getLookAndFeel().findColour(juce::TextButton::buttonOnColourId) == hex("#FF0000"));
        const auto image = activate.createComponentSnapshot(activate.getLocalBounds(), true, 1.0F);
        CHECK(distance(image.getPixelAt(activate.getWidth() / 2, 4), hex("#FF0000")) < 24);
    });
}

// The theme is derived once per branding: adjustTheme runs once each time the branding is set,
// never again as the window refreshes (each keystroke in a field refreshes it).
TEST_CASE("theme: adjustTheme runs once per branding", "[theme][screens]") {
    using afterglow::juce_adapter::ActivationWindow;
    using afterglow::juce_adapter::LicenseController;
    int calls = 0;
    Branding b;
    b.accent = hex("#3E63DD");
    b.adjustTheme = [&calls](Theme&) { ++calls; };
    LicenseController controller(
        [] { return std::unique_ptr<afterglow::juce_adapter::Backend>(); });
    ActivationComponent s(controller);
    s.setSize(520, 500);
    s.setBranding(b);
    CHECK(calls == 1);
    afterglow::test::pickTab(s, "Free trial");
    for (auto* e : visible<juce::TextEditor>(s)) {
        e->setText("you@example.com", true); // each change refreshes the window
    }
    s.setText(nullptr);
    CHECK(calls == 1);
    ActivationWindow window(controller, "Licence");
    calls = 0;
    window.setBranding(b);
    CHECK(calls == 1);
    CHECK(window.getBackgroundColour() == window.screens().skin().theme().bg);
}

TEST_CASE("contrast: a plugin's weak colours are named, never changed", "[theme]") {
    Branding weak;
    weak.colours.background = juce::Colour(0xFF202020);
    weak.colours.mutedText = juce::Colour(0xFF505050);  // 2.2:1, under 4.5 for words
    weak.colours.border = juce::Colour(0xFF2A2A2A);     // 1.1:1, under 3 for an edge
    weak.colours.accent = juce::Colour(0xFFFFC062);     // gold
    weak.colours.accentText = juce::Colour(0xFFFFD080); // on the gold accent: unreadable
    std::set<juce::String> named;
    for (const auto& i : contrastIssues(weak)) {
        named.insert(i.what);
        CHECK(i.ratio < i.needed);
    }
    CHECK(named.count("text-2 on bg") == 1);
    CHECK(named.count("control border on bg") == 1);
    CHECK(named.count("on-accent on accent") == 1);
    CHECK(named.count("text on bg") == 0);
    CHECK(themeFor(weak).text2 == *weak.colours.mutedText);
    CHECK(themeFor(weak).accent == *weak.colours.accent);
}

// One filled primary at most, 32-pixel targets that look clickable, padded and named fields,
// in every state.
TEST_CASE("theme: one primary, 32-pixel targets, padded fields", "[theme][screens]") {
    ScreenPreviewOptions o;
    o.sizes = {{520, 500}, {440, 380}};
    forEachScreenState(Branding{}, o, [](const juce::String& state, ActivationComponent& s) {
        INFO(state << " at " << s.getWidth());
        int primaries = 0;
        for (auto* b : visible<juce::Button>(s)) {
            INFO(b->getButtonText());
            primaries += buttonRole(*b) == ButtonRole::primary ? 1 : 0;
            CHECK(b->getHeight() >= 32);
            CHECK(b->getMouseCursor() == juce::MouseCursor::PointingHandCursor);
        }
        CHECK(primaries <= 1);
        for (auto* e : visible<juce::TextEditor>(s)) {
            CHECK(e->getLeftIndent() >= 12);   // the words off the field's edge
            CHECK(e->getTitle().isNotEmpty()); // named for a screen reader
            CHECK(e->getHeight() == 36);
        }
    });
    inState("unlicensed", Branding{}, {520, 500}, [](ActivationComponent& s) {
        CHECK(buttonRole(afterglow::test::button(s, "Activate")) == ButtonRole::primary);
        CHECK(buttonRole(afterglow::test::button(s, "Sign in with your account")) ==
              ButtonRole::secondary);
    });
    inState("licensed", Branding{}, {520, 500}, [](ActivationComponent& s) {
        CHECK(buttonRole(afterglow::test::button(s, "Remove from this computer")) ==
              ButtonRole::danger);
    });
}

// The ring: a gap of the colour under it, then two pixels of the focus colour, outside the
// control; shown after a key, hidden after a click.
TEST_CASE("theme: the keyboard focus ring", "[theme]") {
    const SkinLookAndFeel skin(Branding{});
    juce::Image image(juce::Image::ARGB, 60, 40, true, juce::SoftwareImageType());
    {
        juce::Graphics g(image);
        g.fillAll(skin.theme().bg);
        skin.drawFocusRing(g, {10.0F, 10.0F, 40.0F, 20.0F}, 8.0F, juce::Colours::red);
    }
    CHECK(distance(image.getPixelAt(30, 7), skin.theme().focus) < 24); // 3 out: the ring
    CHECK(distance(image.getPixelAt(30, 9), juce::Colours::red) < 24); // 1 out: the gap
    CHECK(image.getPixelAt(30, 15) == skin.theme().bg);                // inside: untouched

    inState("unlicensed", Branding{}, {520, 500}, [](ActivationComponent& s) {
        const auto& look = dynamic_cast<const SkinLookAndFeel&>(s.getLookAndFeel());
        s.keyPressed(juce::KeyPress('a'));
        CHECK(look.focusVisible());
        const juce::MouseEvent click(juce::Desktop::getInstance().getMainMouseSource(), {},
                                     juce::ModifierKeys(), 0.0F, 0.0F, 0.0F, 0.0F, 0.0F, &s, &s,
                                     juce::Time(), {}, juce::Time(), 1, false);
        s.mouseDown(click);
        CHECK_FALSE(look.focusVisible());
    });
}

TEST_CASE("theme: Tab follows the screen in reading order, and stays in it", "[theme]") {
    inState("unlicensed", Branding{}, {520, 500}, [](ActivationComponent& s) {
        CHECK(s.isKeyboardFocusContainer());
        const juce::StringArray want{"Ways to activate",
                                     "Serial, e.g. AGW-XXXXX-XXXXX-XXXXX-XXXXX",
                                     "Activate",
                                     "Sign in with your account",
                                     "Buy",
                                     "Copy diagnostics",
                                     "Afterglow"};
        CHECK(tabOrder(s).joinIntoString(" | ") == want.joinIntoString(" | "));
    });
    inState("trial-tab", Branding{}, {520, 500}, [](ActivationComponent& s) {
        const juce::StringArray want{"Ways to activate",
                                     "Email for the trial (optional)",
                                     "Also email me news and offers",
                                     "Start trial",
                                     "Copy diagnostics",
                                     "Afterglow"};
        CHECK(tabOrder(s).joinIntoString(" | ") == want.joinIntoString(" | "));
    });
}

// The confirm sheet: Cancel first in its own Tab loop, Esc cancels, and Enter on the window
// behind it presses nothing.
TEST_CASE("theme: the remove sheet keeps the keys to itself", "[theme][screens]") {
    inState("remove", Branding{}, {520, 500}, [](ActivationComponent& s) {
        auto sheets = visible<afterglow::juce_adapter::detail::ConfirmSheet>(s);
        REQUIRE(sheets.size() == 1);
        auto& sheet = *sheets.front();
        CHECK(sheet.isKeyboardFocusContainer());
        CHECK(tabOrder(sheet) == juce::StringArray{"Cancel", "Remove"});
        CHECK(buttonRole(sheet.confirmButton()) == ButtonRole::dangerFilled);
        CHECK(sheet.getBounds() == s.getLocalBounds()); // the scrim covers the window
        CHECK(afterglow::test::misfits(sheet).empty());
        CHECK(s.getLocalBounds().reduced(20).contains(sheet.sheetBounds()));
        bool confirmed = false;
        bool cancelled = false;
        sheet.onConfirm = [&] { confirmed = true; };
        sheet.onCancel = [&, close = sheet.onCancel] {
            cancelled = true;
            close();
        };
        CHECK_FALSE(s.keyPressed(juce::KeyPress(juce::KeyPress::returnKey)));
        CHECK(s.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)));
        CHECK(afterglow::test::waitFor([&] { return cancelled; })); // a click is posted
        CHECK_FALSE(confirmed);
        CHECK_FALSE(sheet.isVisible());
    });
}

// The window's own fonts: the system's (San Francisco, Segoe UI); a plugin's family where it
// gives one, the serial staying monospaced.
TEST_CASE("theme: system fonts, or the plugin's", "[theme]") {
    const SkinLookAndFeel plain(Branding{});
    const auto body = plain.uiFont(13.0F, 400);
#if JUCE_WINDOWS
    CHECK(body.getTypefaceName() == "Segoe UI");
#endif
    CHECK(plain.monoFont(13.0F).getTypefaceName() != body.getTypefaceName());
    // Courier New where the system has it (macOS, Windows), else a family it does have: one
    // it lacks gives way to the system's (the next test).
    const auto installed = juce::Font::findAllTypefaceNames();
    REQUIRE_FALSE(installed.isEmpty());
    const juce::String family =
        installed.contains("Courier New") ? juce::String("Courier New") : installed[0];
    Branding b;
    b.fonts.body.family = family;
    const SkinLookAndFeel own(b);
    CHECK(own.uiFont(13.0F, 400).getTypefaceName() == family);
    CHECK(own.uiFont(20.0F, 600).getTypefaceName() == family); // headlines too
    CHECK(own.monoFont(13.0F).getTypefaceName() == plain.monoFont(13.0F).getTypefaceName());
}

// A family the system lacks still gives a font that measures: JUCE 8.0.0 and 8.0.1 on Windows
// make no typeface for one, and measuring that crashed.
TEST_CASE("theme: a plugin's family the system lacks still measures", "[theme]") {
    Branding b;
    b.fonts.body.family = "Afterglow No Such Family";
    const SkinLookAndFeel own(b);
    for (const int weight : {400, 500, 600}) {
        const auto f = own.uiFont(13.0F, weight);
        CHECK(f.getTypefacePtr() != nullptr);
        CHECK(f.getHeight() > 0.0F);
        CHECK(afterglow::juce_adapter::compat::textWidth(f, "Activate") > 0.0F);
    }
}

// Every state at the window's smallest, default and largest sizes, in the neutral themes and a
// branded one: nothing overlaps, falls off the screen or is narrower than its words.
TEST_CASE("layout: every state fits every size, in every look", "[theme][screens]") {
    using afterglow::juce_adapter::ActivationWindow;
    std::vector<std::pair<const char*, Branding>> looks;
    Branding plain;
    plain.trialIncludes = {"Every preset and effect", "Unlimited exports",
                           "Free updates for a year"};
    looks.emplace_back("dark", plain);
    Branding light = plain;
    light.appearance = Branding::Appearance::light;
    looks.emplace_back("light", light);
    Branding gold = plain;
    gold.accent = hex("#C9A96E");
    gold.background = hex("#1C2127");
    gold.fonts.body.family = "Avenir Next";
    looks.emplace_back("gold", gold);
    ScreenPreviewOptions o;
    o.sizes = {{ActivationWindow::kMinWidth, ActivationWindow::kMinHeight},
               {ActivationWindow::kWidth, ActivationWindow::kHeight},
               {ActivationWindow::kMaxWidth, ActivationWindow::kMaxHeight}};
    for (const auto& [lookName, look] : looks) {
        const char* name = lookName;
        forEachScreenState(look, o, [&](const juce::String& state, ActivationComponent& s) {
            INFO(name << ", " << state << ", " << s.getWidth() << " by " << s.getHeight());
            const auto wrong = afterglow::test::misfits(s);
            for (const auto& w : wrong) {
                UNSCOPED_INFO(w);
            }
            CHECK(wrong.empty());
            for (auto* e : visible<juce::TextEditor>(s)) {
                if (e->getText().isNotEmpty()) {
                    continue;
                }
                // A field's example shows whole: its words, indent and border.
                const float needs = afterglow::juce_adapter::compat::textWidth(
                                        e->getFont(), e->getTextToShowWhenEmpty()) +
                                    static_cast<float>(e->getLeftIndent()) + 2.0F;
                INFO(e->getTextToShowWhenEmpty() << " needs " << needs);
                CHECK(needs <= static_cast<float>(e->getWidth()));
            }
        });
    }
}

// The headline stays put as the licence changes: the same top in every state at a size.
TEST_CASE("layout: the headline is where it was, in every state", "[theme][screens]") {
    using afterglow::juce_adapter::ActivationWindow;
    using afterglow::juce_adapter::detail::ScreenLabel;
    for (const auto& size :
         {std::pair{ActivationWindow::kMinWidth, ActivationWindow::kMinHeight},
          std::pair{ActivationWindow::kWidth, ActivationWindow::kHeight},
          std::pair{ActivationWindow::kMaxWidth, ActivationWindow::kMaxHeight}}) {
        ScreenPreviewOptions o;
        o.sizes = {size};
        std::set<int> tops;
        forEachScreenState(Branding{}, o, [&](const juce::String& state, ActivationComponent& s) {
            int top = -1;
            for (auto* l : visible<ScreenLabel>(s)) {
                if (l->role() == afterglow::juce_adapter::TextRole::headline) {
                    top = l->getY();
                }
            }
            INFO(state << " at " << size.first << " by " << size.second << ": " << top);
            CHECK(top > 0);
            tops.insert(top);
        });
        INFO(size.first << " by " << size.second);
        CHECK(tops.size() == 1);
    }
}
