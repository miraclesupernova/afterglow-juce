// The window's icons and spinner. Included by afterglow_juce.cpp (and .mm, which adds the
// Apple reading of prefersReducedMotion()).

#include "third_party/lucide/lucide_icons.h"

#if JUCE_MAC
#import <AppKit/AppKit.h>
#endif

#include <array>
#include <iterator>

namespace afterglow::juce_adapter {
namespace {

template <std::size_t N> juce::Path parsed(const char* const (&paths)[N]) {
    juce::Path out;
    for (const char* d : paths) {
        out.addPath(juce::Drawable::parseSVGPath(d));
    }
    return out;
}

juce::Path build(Icon icon) {
    namespace l = lucide;
    switch (icon) {
    case Icon::none:
        return {};
    case Icon::alert:
        return parsed(l::kAlert);
    case Icon::bag:
        return parsed(l::kBag);
    case Icon::check:
        return parsed(l::kCheck);
    case Icon::clock:
        return parsed(l::kClock);
    case Icon::copy:
        return parsed(l::kCopy);
    case Icon::download:
        return parsed(l::kDownload);
    case Icon::external:
        return parsed(l::kExternal);
    case Icon::fileDown:
        return parsed(l::kFileDown);
    case Icon::fileUp:
        return parsed(l::kFileUp);
    case Icon::key:
        return parsed(l::kKey);
    case Icon::refresh:
        return parsed(l::kRefresh);
    case Icon::trash:
        return parsed(l::kTrash);
    case Icon::user:
        return parsed(l::kUser);
    case Icon::users:
        return parsed(l::kUsers);
    case Icon::warn:
        return parsed(l::kWarn);
    case Icon::wave:
        return parsed(l::kWave);
    case Icon::wifiOff:
        return parsed(l::kWifiOff);
    case Icon::xCircle:
        return parsed(l::kXCircle);
    }
    return {};
}

} // namespace

const juce::Path& iconPath(Icon icon) {
    static const auto paths = [] {
        std::array<juce::Path, static_cast<std::size_t>(Icon::xCircle) + 1> all;
        for (std::size_t i = 0; i < all.size(); ++i) {
            all[i] = build(static_cast<Icon>(i));
        }
        return all;
    }();
    return paths[static_cast<std::size_t>(icon)];
}

void drawIcon(juce::Graphics& g, Icon icon, juce::Rectangle<float> box, juce::Colour colour,
              float strokeWidth) {
    if (icon == Icon::none || box.isEmpty()) {
        return;
    }
    const float scale = box.getWidth() / 24.0F;
    juce::Path p = iconPath(icon);
    p.applyTransform(juce::AffineTransform::scale(scale).translated(box.getX(), box.getY()));
    g.setColour(colour);
    g.strokePath(p, juce::PathStrokeType(strokeWidth * scale, juce::PathStrokeType::curved,
                                         juce::PathStrokeType::rounded));
}

namespace detail {

void drawSpinner(juce::Graphics& g, juce::Rectangle<float> box, juce::Colour colour, float angle) {
    const float scale = box.getWidth() / 24.0F;
    const auto centre = box.getCentre();
    const float r = 9.0F * scale;
    const juce::PathStrokeType stroke(3.0F * scale, juce::PathStrokeType::curved,
                                      juce::PathStrokeType::rounded);
    juce::Path ring;
    ring.addEllipse(centre.x - r, centre.y - r, 2 * r, 2 * r);
    g.setColour(colour.withMultipliedAlpha(0.25F));
    g.strokePath(ring, stroke);
    juce::Path arc;
    arc.addCentredArc(centre.x, centre.y, r, r, angle, 0.0F, juce::MathConstants<float>::halfPi,
                      true);
    g.setColour(colour);
    g.strokePath(arc, stroke);
}

bool prefersReducedMotion() {
#if JUCE_MAC
    return [[NSWorkspace sharedWorkspace] accessibilityDisplayShouldReduceMotion] == YES;
#else
    // Windows' setting needs <windows.h>, which this unity source never includes (its macros
    // take ordinary names such as small, min and max): the platform layer reads it.
    return platform::prefersReducedMotion();
#endif
}

} // namespace detail

} // namespace afterglow::juce_adapter
