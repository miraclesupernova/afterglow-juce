// The accent's colours: a port of the server's palette derivation, held to it by the shared
// vectors in vectors/palette.tsv. Included by afterglow_juce.cpp.

#include <array>
#include <cmath>
#include <utility>

namespace afterglow::juce_adapter {
namespace {

constexpr double kMinContrast = 4.5; // WCAG 2.2 AA for body text

struct Rgb {
    std::uint8_t r = 0, g = 0, b = 0;
};
struct Hsl {
    double h = 0, s = 0, l = 0;
};

/// a * b, rounded before it is used. A compiler may fuse a product with the addition after
/// it (GCC does by default, even across statements), which rounds once instead of twice and
/// can move a colour by a step from the server's. Storing the product forces the rounding.
double product(double a, double b) {
    volatile double rounded = a * b;
    return rounded;
}

double clamp01(double v) {
    return std::max(0.0, std::min(1.0, v));
}

double luminance(Rgb c) {
    const auto ch = [](std::uint8_t v) {
        const double s = static_cast<double>(v) / 255;
        return s <= 0.04045 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4);
    };
    return product(0.2126, ch(c.r)) + product(0.7152, ch(c.g)) + product(0.0722, ch(c.b));
}

double contrast(Rgb a, Rgb b) {
    const double la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

Hsl toHsl(Rgb c) {
    const double r = c.r / 255.0, g = c.g / 255.0, b = c.b / 255.0;
    // Which channel is highest, compared as the bytes they are: the server's comparison of
    // the fractions gives the same answer, and floating point isn't compared for equality.
    const std::uint8_t top = std::max(c.r, std::max(c.g, c.b));
    const std::uint8_t bottom = std::min(c.r, std::min(c.g, c.b));
    const double hi = top / 255.0, lo = bottom / 255.0;
    const double l = (hi + lo) / 2;
    if (top == bottom) {
        return {0, 0, l};
    }
    const double d = hi - lo;
    const double s = d / (1 - std::abs(product(2, l) - 1));
    const double h = top == c.r   ? std::fmod((g - b) / d, 6)
                     : top == c.g ? (b - r) / d + 2
                                  : (r - g) / d + 4;
    return {std::fmod(product(h, 60) + 360, 360), s, l};
}

Rgb toRgb(Hsl c) {
    const auto k = [&c](double n) {
        const double kk = std::fmod(n + c.h / 30, 12);
        const double a = c.s * std::min(c.l, 1 - c.l);
        const double v = c.l - product(a, std::max(-1.0, std::min(kk - 3, std::min(9 - kk, 1.0))));
        return static_cast<std::uint8_t>(std::round(clamp01(v) * 255));
    };
    return {k(0), k(8), k(4)};
}

Hsl lighter(Hsl c, double d) {
    c.l = clamp01(c.l + d);
    return c;
}

/// What a theme fixes: the surfaces the accent sits on, which way it moves to stand out
/// (darker on light, lighter on dark), and how its buttons react.
struct ThemeSpec {
    std::array<Rgb, 2> surfaces;
    double step, hover, active;
};

Rgb rgbOf(std::uint32_t argb) {
    return {static_cast<std::uint8_t>(argb >> 16), static_cast<std::uint8_t>(argb >> 8),
            static_cast<std::uint8_t>(argb)};
}

ThemeSpec spec(Branding::Appearance a) {
    const skin::Palette& p = a == Branding::Appearance::light ? skin::kLight : skin::kDark;
    return a == Branding::Appearance::light
               ? ThemeSpec{{rgbOf(p.bg), rgbOf(p.surface)}, -0.01, -0.06, -0.10}
               : ThemeSpec{{rgbOf(p.bg), rgbOf(p.surface)}, 0.01, 0.06, -0.04};
}

/// The text colour for backgrounds of hue h: a near-black or near-white tint of the hue,
/// else black or white, whichever has the best worst contrast. ok: it reaches kMinContrast.
std::pair<Rgb, bool> bestInk(Hsl h, const std::array<Rgb, 3>& backgrounds) {
    const double s = std::min(h.s, 0.6);
    const std::array<Rgb, 4> candidates{toRgb({h.h, s, 0.10}), toRgb({h.h, s, 0.98}), Rgb{0, 0, 0},
                                        Rgb{0xFF, 0xFF, 0xFF}};
    Rgb best;
    double bestScore = -1.0;
    for (const Rgb ink : candidates) {
        double score = 21.0;
        for (const Rgb bg : backgrounds) {
            score = std::min(score, contrast(ink, bg));
        }
        if (score > bestScore) {
            best = ink;
            bestScore = score;
        }
    }
    return {best, bestScore >= kMinContrast};
}

std::uint32_t argbOf(Rgb c) {
    return 0xFF000000U | (std::uint32_t{c.r} << 16) | (std::uint32_t{c.g} << 8) | c.b;
}

} // namespace

AccentColours deriveAccent(juce::Colour accent, Branding::Appearance appearance) {
    const ThemeSpec t = spec(appearance);
    const Hsl base = toHsl({accent.getRed(), accent.getGreen(), accent.getBlue()});
    const auto colours = [&t](Hsl cur, bool adjusted) {
        const std::array<Rgb, 3> states{toRgb(cur), toRgb(lighter(cur, t.hover)),
                                        toRgb(lighter(cur, t.active))};
        const auto [on, ok] = bestInk(cur, states);
        bool reads = true;
        for (const Rgb s : t.surfaces) {
            reads = reads && contrast(states[0], s) >= kMinContrast;
        }
        return std::make_pair(AccentColours{argbOf(states[0]), argbOf(states[1]), argbOf(states[2]),
                                            argbOf(on), adjusted},
                              reads && ok);
    };
    for (int moved = 0; moved < 100; ++moved) {
        const auto [c, fits] = colours(lighter(base, product(t.step, moved)), moved > 0);
        if (fits) {
            return c;
        }
    }
    // Lightness 0 or 1 always fits; reaching here means the steps ran out.
    return colours(lighter(base, product(t.step, 100)), true).first;
}

namespace {

void put(std::uint32_t& slot, const std::optional<juce::Colour>& c) {
    if (c) {
        slot = c->getARGB();
    }
}

/// The plugin's own colours over p, each in the slots it stands for.
void applyScheme(skin::Palette& p, const Branding::Colours& c, Branding::Appearance appearance) {
    put(p.bg, c.background);
    put(p.side, c.background);
    put(p.raised, c.surface);
    put(p.neutralBg, c.surface);
    put(p.surface, c.field);
    put(p.sunken, c.field);
    put(p.text, c.text);
    put(p.muted, c.mutedText);
    if (c.mutedText) { // the quietest words: muted, a step toward the background
        p.subtle = c.mutedText->interpolatedWith(juce::Colour(p.bg), 0.25F).getARGB();
    }
    if (c.accent) {
        const bool light = appearance == Branding::Appearance::light;
        p.primary = p.accent = p.focus = c.accent->getARGB();
        p.primaryHover = (light ? c.accent->darker(0.1F) : c.accent->brighter(0.1F)).getARGB();
        p.primaryActive = (light ? c.accent->darker(0.2F) : c.accent->darker(0.05F)).getARGB();
        p.onPrimary = c.accent->contrasting(1.0F).getARGB();
    }
    put(p.onPrimary, c.accentText);
    put(p.line, c.border);
    put(p.badFg, c.error);
    put(p.warnFg, c.warning);
}

} // namespace

skin::Palette brandedPalette(const Branding& branding) {
    skin::Palette p =
        branding.appearance == Branding::Appearance::light ? skin::kLight : skin::kDark;
    if (branding.accent) {
        const AccentColours a = deriveAccent(*branding.accent, branding.appearance);
        p.primary = a.primary;
        p.primaryHover = a.primaryHover;
        p.primaryActive = a.primaryActive;
        p.onPrimary = a.onPrimary;
        p.accent = a.primary;
        p.focus = a.primary;
    }
    applyScheme(p, branding.colours, branding.appearance);
    return p;
}

LinkColours linkColours(const Branding& branding, const skin::Palette& palette) {
    const juce::Colour text(palette.text);
    if (const auto& link = branding.colours.link) {
        return {*link, link->interpolatedWith(text, 0.5F)};
    }
    return {juce::Colour(palette.muted), text};
}

} // namespace afterglow::juce_adapter
