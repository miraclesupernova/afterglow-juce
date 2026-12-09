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

double contrastRatio(juce::Colour a, juce::Colour b) {
    return contrast({a.getRed(), a.getGreen(), a.getBlue()},
                    {b.getRed(), b.getGreen(), b.getBlue()});
}

AccentColours deriveAccent(juce::Colour accent, Branding::Appearance appearance) {
    const ThemeSpec t = spec(resolvedAppearance(appearance));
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

Branding::Appearance resolvedAppearance(Branding::Appearance a) {
    if (a != Branding::Appearance::system) {
        return a;
    }
    return juce::Desktop::getInstance().isDarkModeActive() ? Branding::Appearance::dark
                                                           : Branding::Appearance::light;
}

namespace detail {

skin::Palette paletteOf(const Theme& t) {
    skin::Palette p = t.dark ? skin::kDark : skin::kLight;
    const auto argb = [](juce::Colour c) { return c.getARGB(); };
    p.bg = p.side = argb(t.bg);
    p.surface = argb(t.field);
    p.raised = p.neutralBg = argb(t.raised);
    p.sunken = argb(t.field); // 0.9.1's fields drew in sunken
    p.line = argb(t.border);
    p.text = p.neutralFg = argb(t.text);
    p.muted = argb(t.text2);
    p.subtle = argb(t.placeholder);
    p.primary = argb(t.accent);
    p.primaryHover = argb(t.accentHover);
    p.primaryActive = argb(t.accentPress);
    p.onPrimary = argb(t.onAccent);
    p.accent = argb(t.accent);
    p.focus = argb(t.focus);
    p.okFg = argb(t.ok.fg);
    p.okBg = argb(t.ok.bg);
    p.infoFg = argb(t.info.fg);
    p.infoBg = argb(t.info.bg);
    p.warnFg = argb(t.warn.fg);
    p.warnBg = argb(t.warn.bg);
    p.badFg = argb(t.bad.fg);
    p.badBg = argb(t.bad.bg);
    return p;
}

} // namespace detail

skin::Palette brandedPalette(const Branding& branding) {
    return detail::paletteOf(themeFor(branding));
}

LinkColours linkColours(const Branding& branding, const skin::Palette& palette) {
    const juce::Colour link = themeFor(branding).link;
    return {link, link.interpolatedWith(juce::Colour(palette.text), 0.5F)};
}

} // namespace afterglow::juce_adapter
