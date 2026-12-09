// deriveTheme(): the design's token derivation, ported from its reference (the design spec's
// tokens.py derive()) and held to its token tables by theme_tokens_test.cpp. themeFor() adds a
// plugin's branding. Included by afterglow_juce.cpp.

#include <cmath>

namespace afterglow::juce_adapter {
namespace theme_detail {
namespace {

juce::Colour rgb(std::uint32_t rrggbb) {
    return juce::Colour(0xFF000000U | rrggbb);
}

/// a mixed toward b by t, each channel rounded half to even as the reference rounds.
juce::Colour mix(juce::Colour a, juce::Colour b, double t) {
    const auto ch = [t](std::uint8_t x, std::uint8_t y) {
        const double v = (x / 255.0 + (y / 255.0 - x / 255.0) * t) * 255.0;
        return static_cast<std::uint8_t>(std::clamp(std::nearbyint(v), 0.0, 255.0));
    };
    return juce::Colour(ch(a.getRed(), b.getRed()), ch(a.getGreen(), b.getGreen()),
                        ch(a.getBlue(), b.getBlue()));
}

double luminance(juce::Colour c) {
    const auto ch = [](std::uint8_t v) {
        const double s = v / 255.0;
        return s <= 0.04045 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * ch(c.getRed()) + 0.7152 * ch(c.getGreen()) + 0.0722 * ch(c.getBlue());
}

/// A colour's hue (0 to 1), lightness and saturation, as HLS gives them.
struct Hls {
    double h = 0, l = 0, s = 0;
};

Hls toHls(juce::Colour c) {
    const double r = c.getRed() / 255.0, g = c.getGreen() / 255.0, b = c.getBlue() / 255.0;
    const double hi = std::max({r, g, b}), lo = std::min({r, g, b});
    const double l = (hi + lo) / 2;
    if (c.getRed() == c.getGreen() && c.getGreen() == c.getBlue()) {
        return {0, l, 0};
    }
    const double d = hi - lo;
    const double s = l <= 0.5 ? d / (hi + lo) : d / (2.0 - hi - lo);
    const double rc = (hi - r) / d, gc = (hi - g) / d, bc = (hi - b) / d;
    const auto top = std::max({c.getRed(), c.getGreen(), c.getBlue()});
    const double h = top == c.getRed()     ? bc - gc
                     : top == c.getGreen() ? 2.0 + rc - bc
                                           : 4.0 + gc - rc;
    return {std::fmod(h / 6.0 + 1.0, 1.0), l, s};
}

juce::Colour fromHls(Hls c) {
    const double l = std::clamp(c.l, 0.0, 1.0), s = std::clamp(c.s, 0.0, 1.0);
    const double m2 = l <= 0.5 ? l * (1.0 + s) : l + s - l * s;
    const double m1 = 2.0 * l - m2;
    const auto v = [m1, m2](double h) {
        h = std::fmod(h + 1.0, 1.0);
        const double x = h < 1.0 / 6   ? m1 + (m2 - m1) * h * 6.0
                         : h < 0.5     ? m2
                         : h < 2.0 / 3 ? m1 + (m2 - m1) * (2.0 / 3 - h) * 6.0
                                       : m1;
        return static_cast<std::uint8_t>(std::nearbyint(std::clamp(x, 0.0, 1.0) * 255.0));
    };
    return juce::Colour(v(c.h + 1.0 / 3), v(c.h), v(c.h - 1.0 / 3));
}

/// The design's neutral sets: graphite on dark and on light.
Theme neutralBase(bool dark) {
    Theme t;
    t.dark = dark;
    if (dark) {
        t.bg = rgb(0x161618), t.surface = rgb(0x1D1D20), t.raised = rgb(0x28282C);
        t.field = t.sunken = rgb(0x111113);
        t.divider = rgb(0x2e2e33), t.border = rgb(0x74747C);
        t.text = rgb(0xEDEDEF), t.text2 = rgb(0xA6A6AF), t.placeholder = rgb(0x8E8E97);
        t.ok = {rgb(0x5FD394), rgb(0x12291D), {}}, t.warn = {rgb(0xF0C04F), rgb(0x2D2410), {}};
        t.bad = {rgb(0xFF8F8F), rgb(0x33171A), {}}, t.info = {rgb(0x8CB6FF), rgb(0x15213A), {}};
        t.dangerFill = rgb(0xD4343A);
        t.scrim = juce::Colours::black.withAlpha(0.55F);
        t.logoBg = rgb(0x2C2C31), t.logoFg = rgb(0xEDEDEF);
        t.buttonShadow = {juce::Colours::black.withAlpha(0.35F), 2, {0, 1}};
        t.sheetShadow = {juce::Colours::black.withAlpha(0.55F), 40, {0, 18}};
        t.segmentShadow = {juce::Colours::black.withAlpha(0.4F), 2, {0, 1}};
    } else {
        t.bg = rgb(0xF6F6F7), t.surface = t.raised = t.field = rgb(0xFFFFFF);
        t.sunken = rgb(0xEDEDEF), t.divider = rgb(0xE3E3E6), t.border = rgb(0x8A8A93);
        t.text = rgb(0x18181B), t.text2 = rgb(0x5B5B63), t.placeholder = rgb(0x6E6E77);
        t.ok = {rgb(0x18794E), rgb(0xE6F6EC), {}}, t.warn = {rgb(0x8A5300), rgb(0xFBF0D9), {}};
        t.bad = {rgb(0xC4292F), rgb(0xFCE8E8), {}}, t.info = {rgb(0x2754C5), rgb(0xE8EFFD), {}};
        t.dangerFill = rgb(0xD1343A);
        const auto ink = rgb(0x101014);
        t.scrim = ink.withAlpha(0.38F);
        t.logoBg = rgb(0xE8E8EB), t.logoFg = rgb(0x18181B);
        t.buttonShadow = {ink.withAlpha(0.14F), 2, {0, 1}};
        t.sheetShadow = {ink.withAlpha(0.22F), 40, {0, 18}};
        t.segmentShadow = {ink.withAlpha(0.16F), 2, {0, 1}};
    }
    t.onDanger = juce::Colours::white;
    return t;
}

/// A colour of the base moved to the background's hue: the base's lightness offset from its
/// own background, kept, and the new background's saturation, scaled by how far it moves.
juce::Colour reHue(juce::Colour token, juce::Colour baseBg, Hls bg, double saturation) {
    const double offset = toHls(token).l - toHls(baseBg).l;
    return fromHls({bg.h, bg.l + offset, bg.s * saturation});
}

/// c moved away from the background's lightness (lighter on dark, darker on light) a percent
/// at a time until it reaches ratio on each of backgrounds.
juce::Colour readingOn(juce::Colour c, std::initializer_list<juce::Colour> backgrounds,
                       double ratio, bool dark) {
    const auto reads = [&](juce::Colour x) {
        return std::all_of(backgrounds.begin(), backgrounds.end(),
                           [&](juce::Colour b) { return contrastRatio(x, b) >= ratio; });
    };
    Hls h = toHls(c);
    for (int step = 0; step < 100 && !reads(c); ++step) {
        h.l = std::clamp(h.l + (dark ? 0.01 : -0.01), 0.0, 1.0);
        c = fromHls(h);
    }
    return c;
}

/// The base re-derived on a background of the plugin's: surfaces, lines and secondary words at
/// the base's offsets, the main words at the base's own lightness, the status fills mixed from
/// the background toward each tone until its words read on it.
void onBackground(Theme& t, juce::Colour background) {
    const Theme base = t;
    const Hls bg = toHls(background);
    const auto at = [&](juce::Colour token, double saturation) {
        return reHue(token, base.bg, bg, saturation);
    };
    t.bg = background;
    t.surface = at(base.surface, 0.95);
    t.raised = at(base.raised, 0.9);
    t.field = at(base.field, 1.0);
    t.sunken = at(base.sunken, 1.0);
    t.divider = at(base.divider, 0.85);
    t.border = at(base.border, 0.6);
    t.text2 = at(base.text2, 0.75);
    t.placeholder = at(base.placeholder, 0.65);
    t.logoBg = at(base.logoBg, 0.9);
    t.text = fromHls({bg.h, toHls(base.text).l, bg.s * 0.8});
    // The offsets keep the base's contrast on its own background, not always on this one (a
    // light background darker than the base's): what falls short moves until it reads.
    t.text = readingOn(t.text, {t.bg, t.surface, t.raised}, 4.5, t.dark);
    t.text2 = readingOn(t.text2, {t.bg, t.surface, t.raised, t.sunken, t.field}, 4.5, t.dark);
    t.placeholder = readingOn(t.placeholder, {t.field}, 4.5, t.dark);
    t.border = readingOn(t.border, {t.bg, t.surface, t.field}, 3.0, t.dark);
    for (Theme::Tone* tone : {&t.ok, &t.info, &t.warn, &t.bad}) {
        // The fill's share of the tone, from 12% (10% on light) down in steps of 2: whole
        // steps, so the last is exactly none rather than a rounding error away from it.
        for (int percent = t.dark ? 12 : 10; percent >= 0; percent -= 2) {
            tone->bg = mix(background, tone->fg, percent / 100.0);
            if (contrastRatio(tone->fg, tone->bg) >= 4.5 &&
                contrastRatio(t.text, tone->bg) >= 4.5) {
                break;
            }
        }
    }
}

/// White or the darkest neutral, whichever reads better on c.
juce::Colour inkOn(juce::Colour c, juce::Colour darkInk) {
    return contrastRatio(c, juce::Colours::white) >= contrastRatio(c, darkInk)
               ? juce::Colours::white
               : darkInk;
}

/// The accent moved toward the text, 2.5% at a time, until it reads (4.5:1) on bg and surface.
juce::Colour readableOn(juce::Colour accent, const Theme& t) {
    juce::Colour a = accent;
    for (int k = 1; k <= 40 && std::min(contrastRatio(a, t.bg), contrastRatio(a, t.surface)) < 4.5;
         ++k) {
        a = mix(accent, t.text, k * 0.025);
    }
    return a;
}

void withAccent(Theme& t, juce::Colour accent) {
    const juce::Colour darkInk = t.dark ? t.field : rgb(0x111113);
    // On-accent must reach 4.5:1: an accent that gives neither ink that is nudged away from the
    // better one until it does.
    juce::Colour a = accent;
    for (int k = 1; k <= 40 && std::max(contrastRatio(a, juce::Colours::white),
                                        contrastRatio(a, darkInk)) < 4.5;
         ++k) {
        const bool white = inkOn(accent, darkInk) == juce::Colours::white;
        a = mix(accent, white ? juce::Colours::black : juce::Colours::white, k * 0.025);
    }
    t.accent = a;
    t.onAccent = inkOn(a, darkInk);
    t.accentText = t.focus = readableOn(a, t);
    const juce::Colour toward = luminance(a) < 0.35 ? juce::Colours::white : juce::Colours::black;
    t.accentHover = mix(a, toward, 0.10);
    t.accentPress = mix(a, toward, 0.18);
    t.accentBg = mix(t.bg, a, 0.10);
    t.accentEdge = contrastRatio(a, t.bg) >= 3.0 ? a : t.accentText;
    t.onEdge = inkOn(t.accentEdge, darkInk);
}

} // namespace
} // namespace theme_detail

Theme deriveTheme(Branding::Appearance appearance, std::optional<juce::Colour> accent,
                  std::optional<juce::Colour> background) {
    using namespace theme_detail;
    Theme t = neutralBase(resolvedAppearance(appearance) == Branding::Appearance::dark);
    if (background) {
        onBackground(t, background->withAlpha(1.0F));
    }
    withAccent(t, accent ? accent->withAlpha(1.0F) : t.text);
    if (accent) { // the monogram's tile in the plugin's colour
        t.logoBg = t.accentEdge, t.logoFg = t.onEdge;
    }
    // The Powered by link: the accent's link colour, or Afterglow's amber made to read.
    t.link = accent ? t.accentText : readableOn(rgb(0xFFC062), t);
    for (Theme::Tone* tone : {&t.ok, &t.info, &t.warn, &t.bad}) {
        tone->line = mix(tone->bg, tone->fg, 0.35);
    }
    return t;
}

Branding::Appearance appearanceOn(juce::Colour background) {
    const juce::Colour bg = background.withAlpha(1.0F);
    return contrastRatio(bg, juce::Colours::white) >= contrastRatio(bg, juce::Colours::black)
               ? Branding::Appearance::dark
               : Branding::Appearance::light;
}

Theme themeFor(const Branding& b) {
    auto bg = b.background ? b.background : b.colours.background;
    // A background decides the words: light ones on a dark background, dark on a light one.
    const Branding::Appearance appearance = bg ? appearanceOn(*bg) : b.appearance;
    Theme t = deriveTheme(appearance, b.colours.accent ? b.colours.accent : b.accent, bg);
    const auto put = [](juce::Colour& slot, const std::optional<juce::Colour>& c) {
        if (c) {
            slot = *c;
        }
    };
    // The 0.9.1 scheme: each colour set used as given, never moved for contrast.
    const Branding::Colours& c = b.colours;
    put(t.raised, c.surface);
    put(t.field, c.field);
    put(t.text, c.text);
    put(t.text2, c.mutedText);
    put(t.placeholder, c.mutedText);
    put(t.onAccent, c.accentText);
    put(t.border, c.border);
    put(t.bad.fg, c.error);
    put(t.warn.fg, c.warning);
    put(t.link, c.link);
    if (c.accent) { // as given, the focus ring too; its text black or white unless set
        const juce::Colour a = c.accent->withAlpha(1.0F);
        const juce::Colour toward =
            theme_detail::luminance(a) < 0.35 ? juce::Colours::white : juce::Colours::black;
        t.accent = t.focus = t.accentEdge = t.accentText = a;
        t.accentHover = theme_detail::mix(a, toward, 0.10);
        t.accentPress = theme_detail::mix(a, toward, 0.18);
        t.onAccent = t.onEdge = c.accentText ? *c.accentText : a.contrasting(1.0F);
        t.logoBg = t.accentEdge, t.logoFg = t.onEdge;
    }
    if (b.adjustTheme) {
        b.adjustTheme(t);
    }
    return t;
}

} // namespace afterglow::juce_adapter
