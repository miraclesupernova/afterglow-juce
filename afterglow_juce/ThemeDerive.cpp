// deriveTheme(): the design's token derivation, ported from its reference (the design spec's
// window theme) and held to its colours by theme_test.cpp. themeFor() adds a
// plugin's branding. Included by afterglow_juce.cpp.

#include <array>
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

/// c moved toward another colour, a twentieth at a time, until it reaches ratio on every ground.
juce::Colour readable(juce::Colour c, const std::vector<juce::Colour>& grounds, juce::Colour toward,
                      double ratio) {
    juce::Colour x = c;
    for (int step = 1; step <= 20; ++step) {
        if (std::all_of(grounds.begin(), grounds.end(),
                        [&](juce::Colour g) { return contrastRatio(x, g) >= ratio; })) {
            break;
        }
        x = mix(c, toward, step * 0.05);
    }
    return x;
}

constexpr double kReads = 4.7;    ///< 4.5 asked of words, and a little for rounding.
constexpr double kOutlines = 3.1; ///< 3 asked of a control's outline, the same way.

/// How strong each light is behind the logo and in the corner, how strong it still is where
/// words stand, and the glass over it. A light window's lights are colours on near white.
struct Strengths {
    double logo, corner, words, notice, noticeFoot, noticeRim;
};
Strengths strengthsOf(bool dark) {
    return dark ? Strengths{0.25, 0.13, 0.17, 0.24, 0.10, 0.62}
                : Strengths{0.22, 0.10, 0.24, 0.17, 0.08, 0.50};
}

juce::Colour white(double alpha) {
    return juce::Colours::white.withAlpha(static_cast<float>(alpha));
}

/// How much of the lights a background takes: 1 as designed, down to 0; below that the glass
/// goes too (glassOf).
double lightOf(double taken) {
    return std::max(0.0, taken);
}

/// How much of the glass a background takes: with no light, two fifths, so that panels and
/// buttons still show, and none only where words would stop reading on them (taken -0.4).
double glassOf(double taken) {
    return taken >= 0.0 ? 0.4 + 0.6 * taken : std::max(0.0, 0.4 + taken);
}

/// Where words stand under light at this strength: on the background, a panel or a button in
/// one, the tabs, and a notice.
void addGrounds(std::vector<juce::Colour>& out, const Theme& t, juce::Colour light, double taken) {
    const Strengths s = strengthsOf(t.dark);
    const juce::Colour lit = mix(t.bg, light, s.words * lightOf(taken));
    if (t.dark) {
        const juce::Colour panel = mix(lit, juce::Colours::white, 0.1 * glassOf(taken));
        out.push_back(panel);
        out.push_back(mix(panel, juce::Colours::white, 0.12 * glassOf(taken)));
    } else {
        out.push_back(lit);
        out.push_back(mix(t.bg, juce::Colours::black, 0.06 * glassOf(taken))); // behind the tabs
    }
    out.push_back(mix(lit, light, s.notice * lightOf(taken)));
}

/// The words, and how much of the lights the background takes before they stop reading on it: a
/// mid-toned background of the plugin's gets less light, down to none, then less glass.
double textAndLight(Theme& t, const std::vector<juce::Colour>& lights) {
    const juce::Colour plain = mix(rgb(t.dark ? 0xF6F5F8 : 0x17151C), t.bg, 0.03);
    const juce::Colour toward = t.dark ? juce::Colours::white : juce::Colours::black;
    std::vector<juce::Colour> grounds;
    for (int tenths = 10; tenths >= -4; --tenths) {
        grounds.clear();
        for (const juce::Colour light : lights) {
            addGrounds(grounds, t, light, tenths / 10.0);
        }
        t.text = readable(plain, grounds, toward, 4.6);
        const bool reads = std::all_of(grounds.begin(), grounds.end(), [&t](juce::Colour ground) {
            return contrastRatio(t.text, ground) >= 4.5;
        });
        if (t.text == plain || (tenths <= 0 && reads)) {
            return tenths / 10.0;
        }
    }
    return -0.4;
}

/// The surfaces: plain colours for the maths and for a plugin's own parts, and the glass the
/// window draws them as.
void surfaces(Theme& t, double lightTaken) {
    const bool d = t.dark;
    const double glass = glassOf(lightTaken);
    const juce::Colour black = juce::Colours::black, paper = juce::Colours::white;
    t.surface = mix(t.bg, paper, d ? 0.10 * glass : 0.92);
    t.raised = mix(t.bg, paper, d ? 0.12 * glass : 1.0);
    t.field = mix(t.bg, d ? black : paper, d ? 0.32 : 0.7);
    t.sunken = mix(t.bg, black, d ? 0.3 : 0.06 * glass);
    t.divider = mix(t.bg, t.text, d ? 0.14 : 0.12);
    t.sheet = mix(t.bg, paper, d ? 0.09 * glass : 0.8);
    t.dangerWell = d ? black.withAlpha(0.3F) : paper;
    const juce::Colour rimFoot = d ? white(0.08) : t.text.withAlpha(0.13F);
    t.surfaceGlass = {t.surface, white(d ? 0.1 * glass : 0.92), white(d ? 0.045 * glass : 0.62),
                      white(d ? 0.28 : 1.0), rimFoot};
    t.raisedGlass = {
        t.raised, white(d ? 0.12 * glass : 1.0), white(d ? 0.06 * glass : 0.8), {}, {}};
    t.dangerFill = rgb(0xD93A4B);
    t.onDanger = paper;
    t.dangerGlass = {t.dangerFill, t.dangerFill, rgb(0xB92138), white(0.4), white(0.0)};
    t.scrim = d ? rgb(0x06050A).withAlpha(0.66F) : rgb(0x18141E).withAlpha(0.5F);
}

/// White or the darkest ink, whichever reads better on c.
juce::Colour inkOn(juce::Colour c) {
    const juce::Colour ink = rgb(0x100C14);
    return contrastRatio(c, juce::Colours::white) > contrastRatio(c, ink) ? juce::Colours::white
                                                                          : ink;
}

/// The accent and what is drawn in it; without one, the text colour takes its place.
void withAccent(Theme& t, juce::Colour accent) {
    const juce::Colour paper = juce::Colours::white, black = juce::Colours::black;
    const juce::Colour on = inkOn(accent);
    // An accent that gives neither ink 4.5:1 is nudged away from the better one until it does.
    const juce::Colour a = readable(accent, {on}, on == paper ? black : paper, 4.5);
    t.accent = a;
    t.onAccent = on;
    t.accentHover = mix(a, paper, on == paper ? 0.06 : 0.24);
    t.accentPress = on == paper ? mix(a, black, 0.16) : a;
    if (contrastRatio(t.accentHover, on) < 4.5) {
        t.accentHover = a;
    }
    t.accentText = t.focus = t.link = readable(a, litGrounds(t), t.text, kReads);
    t.accentBg = mix(t.bg, a, 0.10);
    if (contrastRatio(t.text, t.accentBg) < 4.5) {
        t.accentBg = t.bg; // the drop overlay's words come first
    }
    t.accentEdge = contrastRatio(a, t.bg) >= 3.0 ? a : t.accentText;
    t.onEdge = inkOn(t.accentEdge);
    t.accentGlass = {t.accent, t.accentHover, t.accentPress, white(0.55), white(0.0)};
}

/// The status tones on a background: each light, the glass of its notice, and the words.
void withTones(Theme& t, double lightTaken) {
    struct Row {
        Theme::Tone* tone;
        std::uint32_t dark, light;
    };
    const Strengths s = strengthsOf(t.dark);
    for (const auto& [tone, dark, light] :
         {Row{&t.ok, 0x6EE3A1, 0x12693C}, Row{&t.info, 0x93BBFF, 0x1F53B8},
          Row{&t.warn, 0xFFC95C, 0x7E4A00}, Row{&t.bad, 0xFF9DAB, 0xAE1F3E}}) {
        const juce::Colour hue = rgb(t.dark ? dark : light);
        const auto of = [hue](double alpha) { return hue.withAlpha(static_cast<float>(alpha)); };
        tone->fg = hue;
        tone->light = of(s.logo * lightOf(lightTaken));
        // Where the notice stands, the light still falls: the plain fill is both together.
        tone->bg =
            mix(mix(t.bg, hue, s.words * lightOf(lightTaken)), hue, s.notice * lightOf(lightTaken));
        tone->line = of(s.noticeRim);
        tone->glass = {tone->bg, of(s.notice * lightOf(lightTaken)),
                       of(s.noticeFoot * lightOf(lightTaken)), tone->line, tone->line};
    }
}

/// The words and outlines that must read under every light: called once the lights are known.
void readUnderLight(Theme& t) {
    const auto grounds = litGrounds(t);
    auto quiet = grounds;
    quiet.push_back(t.sunken); // the tabs not picked
    t.text2 = readable(mix(t.text, t.bg, 0.3), quiet, t.text, kReads);
    t.placeholder = readable(t.text2, {t.field}, t.text, kReads);
    // On a light window the controls are white: their outline is held to the fill inside it and
    // the plain background, on a dark one to the light too.
    auto outlined = t.dark ? grounds : std::vector<juce::Colour>{};
    outlined.insert(outlined.end(), {t.bg, t.field});
    t.border = readable(mix(t.bg, t.text, 0.3), outlined, t.text, kOutlines);
    for (Theme::Tone* tone : {&t.ok, &t.info, &t.warn, &t.bad}) {
        tone->fg = readable(tone->fg, grounds, t.text, kReads);
    }
}

/// A plain colour that the glass draws in more than one place, changed by the plugin with the
/// glass left as it was: the plugin's colour is what the window shows.
void keepOwnColours(Theme& t, const Theme& derived) {
    const auto same = [](const ThemeGlass& a, const ThemeGlass& b) {
        return a.of == b.of && a.top == b.top && a.bottom == b.bottom && a.rimTop == b.rimTop &&
               a.rimBottom == b.rimBottom;
    };
    const auto moved = [](float a, float b) { return a < b || a > b; };
    if (same(t.accentGlass, derived.accentGlass) &&
        (t.accentHover != derived.accentHover || t.accentPress != derived.accentPress)) {
        t.accentGlass = {}; // the main button's own colours under the pointer and pressed
    }
    if (same(t.surfaceGlass, derived.surfaceGlass) && t.divider != derived.divider) {
        t.surfaceGlass.rimTop = t.surfaceGlass.rimBottom = t.divider; // the panels' outline
    }
    if (t.surface != derived.surface && t.sheet == derived.sheet) {
        t.sheet = t.surface; // a panel of the plugin's own: the confirm sheet is one too
    }
    if (moved(t.radii.control, derived.radii.control) &&
        !moved(t.radii.smallControl, derived.radii.smallControl)) {
        t.radii.smallControl = t.radii.control; // the buttons' corners, the small ones' too
    }
}

} // namespace
} // namespace theme_detail

namespace detail {

juce::Colour litGround(const Theme& t, juce::Colour light) {
    // Where words can stand the light is weaker than behind the logo (on a light window it is
    // counted a little stronger, for the corner's that falls there too).
    const auto s = theme_detail::strengthsOf(t.dark);
    const juce::Colour lit = theme_detail::mix(
        t.bg, light.withAlpha(1.0F), std::min(1.0, light.getFloatAlpha() / s.logo * s.words));
    if (t.surface != t.surfaceGlass.of) {
        return lit; // the plugin's own panels are flat: words stand on the background beside them
    }
    // As given, not as kept: a colour keeps its alpha in a byte.
    const double glass = std::round(100.0 * t.surfaceGlass.top.getFloatAlpha()) / 100.0;
    return t.dark ? theme_detail::mix(lit, juce::Colours::white, glass) : lit;
}

juce::Colour captionColour(const Theme& t) {
    const auto quiet = [&t](juce::Colour ground) {
        return theme_detail::mix(ground, t.text.withAlpha(1.0F), 0.86);
    };
    for (const auto* tone : {&t.ok, &t.info, &t.warn, &t.bad}) {
        if (contrastRatio(quiet(tone->bg), tone->bg) < 4.6) { // 4.5, and a little for rounding
            return t.text;
        }
    }
    return t.text.withMultipliedAlpha(0.86F);
}

std::vector<juce::Colour> litGrounds(const Theme& t) {
    std::vector<juce::Colour> out;
    for (const juce::Colour light :
         {t.light, t.ok.light, t.info.light, t.warn.light, t.bad.light}) {
        out.push_back(litGround(t, light));
    }
    return out;
}

} // namespace detail

Theme deriveTheme(Branding::Appearance appearance, std::optional<juce::Colour> accent,
                  std::optional<juce::Colour> background) {
    using namespace theme_detail;
    Theme t;
    t.dark = resolvedAppearance(appearance) == Branding::Appearance::Dark;
    t.bg = background ? background->withAlpha(1.0F) : rgb(t.dark ? 0x161618 : 0xF4F4F5);
    const juce::Colour light = accent ? accent->withAlpha(1.0F) : rgb(0xFF8E6E);
    std::vector<juce::Colour> lights{light};
    for (const std::uint32_t c : t.dark ? std::array{0x6EE3A1U, 0x93BBFFU, 0xFFC95CU, 0xFF9DABU}
                                        : std::array{0x12693CU, 0x1F53B8U, 0x7E4A00U, 0xAE1F3EU}) {
        lights.push_back(rgb(c));
    }
    const double taken = textAndLight(t, lights);
    const Strengths s = strengthsOf(t.dark);
    t.light = light.withAlpha(static_cast<float>(s.logo * lightOf(taken)));
    if (accent) {
        t.cornerLight = light.withAlpha(static_cast<float>(s.corner * lightOf(taken)));
    }
    surfaces(t, taken);
    withTones(t, taken);
    readUnderLight(t);
    withAccent(t, accent ? light : t.text);
    if (accent) { // the monogram's tile in the plugin's colour
        t.logoBg = t.accentEdge, t.logoFg = t.onEdge;
    } else {
        t.logoBg = t.raised, t.logoFg = t.text;
    }
    return t;
}

Branding::Appearance appearanceOn(juce::Colour background) {
    const juce::Colour bg = background.withAlpha(1.0F);
    return contrastRatio(bg, juce::Colours::white) >= contrastRatio(bg, juce::Colours::black)
               ? Branding::Appearance::Dark
               : Branding::Appearance::Light;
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
        t.accentGlass = {}; // as given is flat, too
        t.light = a.withAlpha(t.light.getAlpha());
        t.cornerLight = a.withAlpha(t.cornerLight.value_or(t.light).getAlpha());
        t.onAccent = t.onEdge = c.accentText ? *c.accentText : a.contrasting(1.0F);
        t.logoBg = t.accentEdge, t.logoFg = t.onEdge;
    }
    if (b.adjustTheme) {
        const Theme derived = t;
        b.adjustTheme(t);
        theme_detail::keepOwnColours(t, derived);
    }
    return t;
}

} // namespace afterglow::juce_adapter
