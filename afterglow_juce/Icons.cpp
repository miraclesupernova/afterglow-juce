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
    case Icon::Empty:
        return {};
    case Icon::Alert:
        return parsed(l::kAlert);
    case Icon::Bag:
        return parsed(l::kBag);
    case Icon::Check:
        return parsed(l::kCheck);
    case Icon::Clock:
        return parsed(l::kClock);
    case Icon::Copy:
        return parsed(l::kCopy);
    case Icon::Download:
        return parsed(l::kDownload);
    case Icon::External:
        return parsed(l::kExternal);
    case Icon::FileDown:
        return parsed(l::kFileDown);
    case Icon::FileUp:
        return parsed(l::kFileUp);
    case Icon::Key:
        return parsed(l::kKey);
    case Icon::Refresh:
        return parsed(l::kRefresh);
    case Icon::Trash:
        return parsed(l::kTrash);
    case Icon::User:
        return parsed(l::kUser);
    case Icon::Users:
        return parsed(l::kUsers);
    case Icon::Warn:
        return parsed(l::kWarn);
    case Icon::Wave:
        return parsed(l::kWave);
    case Icon::WifiOff:
        return parsed(l::kWifiOff);
    case Icon::XCircle:
        return parsed(l::kXCircle);
    }
    return {};
}

} // namespace

const juce::Path& iconPath(Icon icon) {
    static const auto paths = [] {
        std::array<juce::Path, static_cast<std::size_t>(Icon::XCircle) + 1> all;
        for (std::size_t i = 0; i < all.size(); ++i) {
            all[i] = build(static_cast<Icon>(i));
        }
        return all;
    }();
    return paths[static_cast<std::size_t>(icon)];
}

void drawIcon(juce::Graphics& g, Icon icon, juce::Rectangle<float> box, juce::Colour colour,
              float strokeWidth) {
    if (icon == Icon::Empty || box.isEmpty()) {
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
