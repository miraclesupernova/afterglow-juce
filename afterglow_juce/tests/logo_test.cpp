// The logo tile without a logo in code: the precedence (the build's logo, the plugin's icon,
// a monogram, a waveform), the monogram's letter and colours, and the icon's decoding and
// size; and the tile as the window draws it.
#include "juce_harness.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cstdlib>

using afterglow::juce_adapter::ActivationComponent;
using afterglow::juce_adapter::Branding;
using afterglow::juce_adapter::contrastRatio;
using afterglow::juce_adapter::deriveTheme;
using afterglow::juce_adapter::forEachScreenState;
using afterglow::juce_adapter::ScreenPreviewOptions;
using afterglow::juce_adapter::Theme;
using afterglow::juce_adapter::themeFor;
using afterglow::juce_adapter::themeIssues;
using afterglow::juce_adapter::detail::buildLogo;
using afterglow::juce_adapter::detail::chooseLogo;
using afterglow::juce_adapter::detail::decodeIconImage;
using afterglow::juce_adapter::detail::iconImageFor;
using afterglow::juce_adapter::detail::iconSizeFor;
using afterglow::juce_adapter::detail::LogoSource;
using afterglow::juce_adapter::detail::monogramOf;
using afterglow::juce_adapter::detail::pluginIcon;
using afterglow::platform::IconImage;

namespace {

std::shared_ptr<const juce::Drawable> drawable(juce::Colour fill) {
    auto d = std::make_shared<juce::DrawableRectangle>();
    d->setRectangle(juce::Parallelogram<float>({0.0F, 0.0F, 44.0F, 44.0F}));
    d->setFill(fill);
    return d;
}

juce::Image solid(int size, juce::Colour c) {
    juce::Image image(juce::Image::ARGB, size, size, true);
    image.clear(image.getBounds(), c);
    return image;
}

std::vector<std::uint8_t> png(const juce::Image& image) {
    juce::MemoryOutputStream out;
    juce::PNGImageFormat().writeImageToStream(image, out);
    const auto* p = static_cast<const std::uint8_t*>(out.getData());
    return {p, p + out.getDataSize()};
}

/// A 32-bit DIB as a Windows icon stores it: rows bottom up, the height doubled for the mask.
std::vector<std::uint8_t> dib(int size, juce::Colour top, juce::Colour rest) {
    std::vector<std::uint8_t> b(40, 0);
    const auto put32 = [&b](std::size_t at, std::uint32_t v) {
        for (std::size_t i = 0; i < 4; ++i) {
            b[at + i] = static_cast<std::uint8_t>((v >> (8U * i)) & 0xFFU);
        }
    };
    put32(0, 40);
    put32(4, static_cast<std::uint32_t>(size));
    put32(8, static_cast<std::uint32_t>(size * 2));
    b[12] = 1;
    b[14] = 32;
    for (int y = size - 1; y >= 0; --y) {
        const juce::Colour c = y == 0 ? top : rest;
        for (int x = 0; x < size; ++x) {
            b.insert(b.end(), {c.getBlue(), c.getGreen(), c.getRed(), c.getAlpha()});
        }
    }
    b.resize(b.size() + static_cast<std::size_t>(size * 4), 0); // the mask
    return b;
}

/// The window's header at its default size, drawn at scale 2 in the "unlicensed" state.
juce::Image header(const Branding& b) {
    ScreenPreviewOptions o;
    o.sizes = {{520, 500}};
    juce::Image out;
    forEachScreenState(b, o, [&](const juce::String& state, ActivationComponent& s) {
        if (state == "unlicensed") {
            out = s.createComponentSnapshot({0, 0, 520, 96}, true, 2.0F);
        }
    });
    return out;
}

} // namespace

TEST_CASE("the logo comes from code, then the build, the icon, the name, a waveform", "[logo]") {
    const auto code = drawable(juce::Colours::red), build = drawable(juce::Colours::blue);
    int iconAsked = 0;
    const auto icon = [&iconAsked] {
        ++iconAsked;
        return solid(48, juce::Colours::green);
    };
    auto c = chooseLogo(code, build, icon, "Kestrel");
    CHECK(c.source == LogoSource::Branding);
    CHECK(c.drawable == code);
    c = chooseLogo(nullptr, build, icon, "Kestrel");
    CHECK(c.source == LogoSource::Build);
    CHECK(c.drawable == build);
    CHECK(iconAsked == 0); // a logo there: the plugin's icon is never read
    c = chooseLogo(nullptr, nullptr, icon, "Kestrel");
    CHECK(c.source == LogoSource::PluginIcon);
    CHECK(c.icon.getWidth() == 48);
    CHECK(iconAsked == 1);
    c = chooseLogo(nullptr, nullptr, [] { return juce::Image(); }, "Kestrel");
    CHECK(c.source == LogoSource::Monogram);
    CHECK(c.letter == "K");
    CHECK(chooseLogo(nullptr, nullptr, {}, "Kestrel").source == LogoSource::Monogram);
    c = chooseLogo(nullptr, nullptr, {}, " - ");
    CHECK(c.source == LogoSource::Glyph);
    CHECK(c.letter.isEmpty());
}

TEST_CASE("the monogram is the name's first letter or digit, upper case", "[logo]") {
    CHECK(monogramOf("Kestrel") == "K");
    CHECK(monogramOf("meridian") == "M");
    CHECK(monogramOf("   Widefield") == "W");
    CHECK(monogramOf("\"Longshadow\"") == "L");
    CHECK(monogramOf("1176 Compressor") == "1");
    CHECK(monogramOf(juce::CharPointer_UTF8("\xf0\x9f\x8e\x9b Mixer")) == "M"); // an emoji first
    CHECK(monogramOf(juce::CharPointer_UTF8("\xe2\x80\x94 Echo")) == "E");      // an em dash
    CHECK(monogramOf(juce::CharPointer_UTF8("\xc3\xa9t\xc3\xa9")) ==            // été
          juce::String(juce::CharPointer_UTF8("\xc3\x89")));                    // É
    // e and a combining acute: the accent stays with its letter.
    CHECK(monogramOf(juce::CharPointer_UTF8("e\xcc\x81lan")) ==
          juce::String(juce::CharPointer_UTF8("E\xcc\x81")));
    CHECK(monogramOf(juce::CharPointer_UTF8("\xc3\xb8rsted")) == // ørsted
          juce::String(juce::CharPointer_UTF8("\xc3\x98")));
    CHECK(monogramOf(juce::CharPointer_UTF8("\xc5\x82\xc3\xb3"
                                            "d\xc5\xba")) == // łódź
          juce::String(juce::CharPointer_UTF8("\xc5\x81")));
    CHECK(monogramOf(juce::CharPointer_UTF8("\xd0\xbf\xd0\xb5\xd1\x87\xd1\x8c")) == // печь
          juce::String(juce::CharPointer_UTF8("\xd0\x9f")));
    CHECK(monogramOf(juce::CharPointer_UTF8("\xe9\x9f\xb3")) == // a CJK ideograph
          juce::String(juce::CharPointer_UTF8("\xe9\x9f\xb3")));
    CHECK(monogramOf("").isEmpty());
    CHECK(monogramOf("  ").isEmpty());
    CHECK(monogramOf(juce::CharPointer_UTF8("\xf0\x9f\x8e\x9b\xe2\x9c\xa8 !")).isEmpty());
}

TEST_CASE("the monogram's tile is the accent's edge, else the neutral logo colours", "[logo]") {
    const Theme dark = deriveTheme(Branding::Appearance::Dark);
    CHECK(dark.logoBg == juce::Colour(0xFF323234));
    CHECK(dark.logoFg == juce::Colour(0xFFEFEEF1));
    const Theme light = deriveTheme(Branding::Appearance::Light);
    CHECK(light.logoBg == juce::Colour(0xFFFFFFFF));
    CHECK(light.logoFg == juce::Colour(0xFF1E1C23));
    const Theme gold =
        deriveTheme(Branding::Appearance::Dark, juce::Colour(0xFFC9A96E), juce::Colour(0xFF1C2127));
    CHECK(gold.logoBg == juce::Colour(0xFFC9A96E));
    CHECK(gold.logoFg == gold.onEdge);
    Branding asGiven;                                  // Branding::colours.accent, used as given
    asGiven.colours.accent = juce::Colour(0xFF3A2A6A); // too dark to edge the dark theme
    const Theme given = themeFor(asGiven);
    CHECK(given.logoBg == juce::Colour(0xFF3A2A6A));
    CHECK(given.logoFg == given.onEdge);
}

TEST_CASE("the monogram reads on its tile for any accent, and the check sees one that doesn't",
          "[logo]") {
    const auto letterIssue = [](const Theme& t) {
        for (const auto& i : themeIssues(t)) {
            if (i.what == "logo letter on logo tile") {
                return true;
            }
        }
        return false;
    };
    for (const auto appearance : {Branding::Appearance::Dark, Branding::Appearance::Light}) {
        CHECK_FALSE(letterIssue(deriveTheme(appearance)));
        for (const juce::uint32 accent : {0xFFC9A96EU, 0xFFE5484DU, 0xFFFFE629U, 0xFF0090FFU,
                                          0xFF30A46CU, 0xFFFFFFFFU, 0xFF000000U, 0xFF7A7A7AU}) {
            const Theme t = deriveTheme(appearance, juce::Colour(accent));
            CHECK(contrastRatio(t.logoFg, t.logoBg) >= 3.0);
            CHECK_FALSE(letterIssue(t));
        }
    }
    Theme t = deriveTheme(Branding::Appearance::Dark);
    t.logoFg = t.logoBg.brighter(0.1F);
    CHECK(letterIssue(t));
}

TEST_CASE("the icon size for the tile: the smallest large enough, else the largest", "[logo]") {
    CHECK(iconSizeFor({16, 32, 48, 256}, 44) == 48);
    CHECK(iconSizeFor({256, 48, 32, 16}, 88) == 256);
    CHECK(iconSizeFor({16, 32, 64, 128, 256, 512, 1024}, 88) == 128);
    CHECK(iconSizeFor({16, 32}, 88) == 32);
    CHECK(iconSizeFor({44}, 44) == 44);
    CHECK(iconSizeFor({}, 44) == -1);
}

TEST_CASE("an icon image decodes from a PNG or a 32-bit DIB, and nothing else", "[logo]") {
    const auto fromPng = decodeIconImage(png(solid(32, juce::Colours::orange)));
    REQUIRE(fromPng.isValid());
    CHECK(fromPng.getWidth() == 32);
    CHECK(fromPng.getPixelAt(5, 5) == juce::Colours::orange);
    const auto fromDib = decodeIconImage(dib(16, juce::Colours::red, juce::Colours::blue));
    REQUIRE(fromDib.isValid());
    CHECK(fromDib.getHeight() == 16);                      // the mask's half left out
    CHECK(fromDib.getPixelAt(3, 0) == juce::Colours::red); // the last row stored is the top
    CHECK(fromDib.getPixelAt(3, 15) == juce::Colours::blue);
    auto cut = dib(16, juce::Colours::red, juce::Colours::blue);
    cut.resize(500);
    CHECK_FALSE(decodeIconImage(cut).isValid());
    auto paletted = dib(16, juce::Colours::red, juce::Colours::blue);
    paletted[14] = 8;
    CHECK_FALSE(decodeIconImage(paletted).isValid());
    CHECK_FALSE(decodeIconImage({}).isValid());
    CHECK_FALSE(decodeIconImage({0x89, 'P', 'N', 'G', 0, 0, 0, 0, 1}).isValid());
}

TEST_CASE("the icon image drawn is the size chosen, decoded and scaled to the tile", "[logo]") {
    const std::vector<IconImage> icon = {{16, png(solid(16, juce::Colours::red))},
                                         {48, png(solid(48, juce::Colours::green))},
                                         {256, png(solid(256, juce::Colours::blue))}};
    const auto at44 = iconImageFor(icon, 44); // the 48, scaled to the tile
    CHECK(at44.getWidth() == 44);
    CHECK(at44.getPixelAt(22, 22) == juce::Colours::green);
    const auto at88 = iconImageFor(icon, 88); // the 256, halved, then scaled
    CHECK(at88.getWidth() == 88);
    CHECK(at88.getPixelAt(44, 44) == juce::Colours::blue);
    CHECK(iconImageFor(icon, 300).getWidth() == 256); // never scaled up
    const std::vector<IconImage> big = {{1024, png(solid(1024, juce::Colours::orange))}};
    CHECK(iconImageFor(big, 44).getWidth() == 44);
    CHECK_FALSE(iconImageFor({}, 44).isValid());
    CHECK_FALSE(iconImageFor({{48, {1, 2, 3}}}, 44).isValid()); // unreadable: none, no failure
}

// An icon whose best size won't decode (a format this doesn't read, a damaged image) shows the
// next best size that does, rather than the monogram.
TEST_CASE("an icon falls back to the next best size that decodes", "[logo]") {
    const std::vector<IconImage> icon = {{16, png(solid(16, juce::Colours::red))},
                                         {48, {1, 2, 3}},
                                         {256, {0x89, 'P', 'N', 'G', 0, 0, 0, 0, 9}},
                                         {32, png(solid(32, juce::Colours::green))}};
    const auto at44 = iconImageFor(icon, 44); // 48 then 256 unreadable: the 32
    REQUIRE(at44.isValid());
    CHECK(at44.getWidth() == 32);
    CHECK(at44.getPixelAt(16, 16) == juce::Colours::green);
    const auto at88 = iconImageFor(icon, 88); // 256, then 48: unreadable; the 32 again
    REQUIRE(at88.isValid());
    CHECK(at88.getWidth() == 32);
}

// An icon made before alpha stores every alpha byte as zero: its AND mask says which pixels
// show; without a mask, all of them do. Never a fully transparent "valid" image.
TEST_CASE("a DIB without alpha is opaque, cut out by its AND mask", "[logo]") {
    const auto red = juce::Colour::fromRGBA(255, 0, 0, 0);
    const auto blue = juce::Colour::fromRGBA(0, 0, 255, 0);
    auto bytes = dib(16, red, blue);
    const auto opaque = decodeIconImage(bytes);
    REQUIRE(opaque.isValid());
    CHECK(opaque.getPixelAt(3, 0) == juce::Colours::red);
    CHECK(opaque.getPixelAt(3, 15) == juce::Colours::blue);
    // The mask's last row is the image's top row; its first bit, the leftmost pixel.
    bytes[bytes.size() - 4] = 0x80;
    const auto masked = decodeIconImage(bytes);
    CHECK(masked.getPixelAt(0, 0).getAlpha() == 0);
    CHECK(masked.getPixelAt(1, 0) == juce::Colours::red);
    CHECK(masked.getPixelAt(0, 15) == juce::Colours::blue);
    bytes.resize(bytes.size() - 64); // no mask at all: opaque
    CHECK(decodeIconImage(bytes).getPixelAt(0, 0) == juce::Colours::red);
    // An image with alpha keeps it, the mask aside.
    const auto half = decodeIconImage(dib(16, juce::Colours::red.withAlpha(0.5F), blue));
    CHECK(half.getPixelAt(0, 0).getAlpha() > 100);
    CHECK(half.getPixelAt(0, 15).getAlpha() == 0);
}

TEST_CASE("this test binary has no icon and no build logo: the monogram", "[logo]") {
    CHECK_FALSE(pluginIcon(44).isValid());
    CHECK_FALSE(pluginIcon(88).isValid());
    CHECK(buildLogo() == nullptr);
}

TEST_CASE("the window draws the monogram's tile, or the logo over it", "[logo]") {
    const auto at = [](const juce::Image& image) { // inside the tile, clear of the letter
        return image.getPixelAt(2 * (24 + 5), 2 * (24 + 22));
    };
    Branding gold;
    gold.accent = juce::Colour(0xFFC9A96E);
    gold.background = juce::Colour(0xFF1C2127);
    gold.productName = "Kestrel";
    const auto near = [](juce::Colour a, juce::Colour b) { // the tile's gradient, by its middle
        return std::abs(a.getRed() - b.getRed()) + std::abs(a.getGreen() - b.getGreen()) +
                   std::abs(a.getBlue() - b.getBlue()) <
               60;
    };
    CHECK(near(at(header(gold)), juce::Colour(0xFFC9A96E)));
    Branding neutral;
    neutral.productName = "Kestrel";
    const auto plain = at(header(neutral)); // glass, with the warm light through it
    CHECK(plain.getRed() > plain.getBlue());
    CHECK(plain.getRed() < 0x90);
    gold.logo = drawable(juce::Colours::red);
    CHECK(at(header(gold)) == juce::Colours::red);
}

// The tile is worked out once per size and branding: painting again only draws it.
TEST_CASE("the logo tile is chosen and laid out once, not on every paint", "[logo]") {
    using afterglow::juce_adapter::detail::logoTileLayouts;
    Branding b;
    b.productName = "Meridian";
    ScreenPreviewOptions o;
    o.sizes = {{520, 500}};
    forEachScreenState(b, o, [&](const juce::String& state, ActivationComponent& s) {
        if (state != "unlicensed") {
            return;
        }
        const auto paint = [&s](float scale) {
            static_cast<void>(s.createComponentSnapshot({0, 0, 520, 96}, true, scale));
        };
        paint(1.0F);
        const int before = logoTileLayouts.load();
        for (int i = 0; i < 5; ++i) {
            paint(1.0F);
        }
        CHECK(logoTileLayouts.load() == before);
        paint(2.0F); // twice the pixels: worked out again
        CHECK(logoTileLayouts.load() == before + 1);
        paint(2.0F);
        CHECK(logoTileLayouts.load() == before + 1);
        b.productName = "Nocturne";
        s.setBranding(b); // another name: another letter
        paint(2.0F);
        CHECK(logoTileLayouts.load() == before + 2);
    });
}

// Not run by default: the header with a monogram in the neutral dark and light themes and the
// gold one, for a person to look at.
// AFTERGLOW_PREVIEW_DIR=/some/folder afterglow_juce_tests "[.logo-preview]"
TEST_CASE("preview: the monogram's header", "[.logo-preview]") {
    const char* dir = std::getenv("AFTERGLOW_PREVIEW_DIR");
    if (dir == nullptr) {
        SKIP("AFTERGLOW_PREVIEW_DIR is not set");
    }
    for (const juce::String look : {"dark", "light", "gold"}) {
        Branding b;
        b.appearance = look == "light" ? Branding::Appearance::Light : Branding::Appearance::Dark;
        b.productName = look == "gold" ? "Kestrel" : "Meridian";
        b.productVersion = "1.3.2";
        if (look == "gold") {
            b.accent = juce::Colour(0xFFC9A96E);
            b.background = juce::Colour(0xFF1C2127);
            b.fonts.body.family = "Avenir Next";
        }
        const juce::File file = juce::File(dir).getChildFile("monogram-" + look + ".png");
        file.deleteFile();
        juce::FileOutputStream out(file);
        REQUIRE(juce::PNGImageFormat().writeImageToStream(header(b), out));
    }
}
