/// @file JuceCompat.h
/// The JUCE versions the module builds against, and the few calls whose API differs between
/// them. Every version check in the module lives here, so the rest of it reads the same on
/// each version. The oldest version supported is the oldest one CI builds and tests.
///
/// The checks compare JUCE_VERSION, which is 0xMMmmbb (7.0.3 is 0x070003), in the
/// preprocessor: a type a version lacks can't be detected any other way in C++17.
#pragma once

// The oldest JUCE the module supports: the first to build every plugin format with today's
// Xcode (7.0.3 dropped Rez for AU resources, and Xcode no longer ships Rez's headers). Checked
// before any code that uses a newer API, so this is the first error an older JUCE sees.
#if JUCE_VERSION < 0x070003
#error "afterglow_juce needs JUCE 7.0.3 or later."
#endif

namespace afterglow::juce_adapter::detail::compat {

/// A font of a height and style flags (juce::Font::bold ...). JUCE 8 deprecates the Font
/// constructors that take a height in favour of FontOptions, which JUCE 7 does not have.
[[nodiscard]] inline juce::Font font(float height, int styleFlags = juce::Font::plain) {
#if JUCE_VERSION >= 0x080000
    return juce::Font{juce::FontOptions{height, styleFlags}};
#else
    return juce::Font{height, styleFlags};
#endif
}

/// A font of a named family, height and style flags.
[[nodiscard]] inline juce::Font font(const juce::String& family, float height,
                                     int styleFlags = juce::Font::plain) {
#if JUCE_VERSION >= 0x080000
    return juce::Font{juce::FontOptions{family, height, styleFlags}};
#else
    return juce::Font{family, height, styleFlags};
#endif
}

/// A font of a named family in one of its styles ("Medium", "Semibold" ...), at a height.
[[nodiscard]] inline juce::Font font(const juce::String& family, const juce::String& style,
                                     float height) {
#if JUCE_VERSION >= 0x080000
    return juce::Font{juce::FontOptions{family, style, height}};
#else
    return juce::Font{family, style, height};
#endif
}

/// A font of a typeface (one made from the plugin's own font data) at a height.
[[nodiscard]] inline juce::Font font(const juce::Typeface::Ptr& typeface, float height) {
#if JUCE_VERSION >= 0x080000
    return juce::Font{juce::FontOptions{typeface}.withHeight(height)};
#else
    return juce::Font{typeface}.withHeight(height);
#endif
}

/// The width of text in a font. JUCE 8.0.2 moved it to GlyphArrangement and deprecated the
/// Font member; JUCE 9 removed it.
[[nodiscard]] inline float textWidth(const juce::Font& font, const juce::String& text) {
#if JUCE_VERSION >= 0x080002
    return juce::GlyphArrangement::getStringWidth(font, text);
#else
    return font.getStringWidthFloat(text);
#endif
}

/// The em of a font's typeface, as a part of the height JUCE gives it (ascent plus descent).
/// JUCE 7 on Linux answers with the ascent instead, about a tenth too much, so there it is
/// measured: an em dash is one em wide. A face without one keeps JUCE's answer.
[[nodiscard]] inline float emOfHeight(const juce::Font& font) {
#if (JUCE_LINUX || JUCE_BSD) && JUCE_VERSION < 0x080000
    constexpr float kMeasuredAt = 100.0F;
    const float em =
        textWidth(font.withHeight(kMeasuredAt), juce::String::charToString(0x2014)) / kMeasuredAt;
    if (em > 0.6F && em <= 1.0F) {
        return em;
    }
#endif
    return font.getHeightInPoints() / font.getHeight();
}

/// font with its em at a size, as CSS gives sizes. Font::withPointHeight(), where that is right.
[[nodiscard]] inline juce::Font sized(const juce::Font& font, float em) {
    return font.withHeight(em / emOfHeight(font));
}

/// Whether font's own typeface has text's characters. JUCE 7 can't say, so there the answer is
/// no: the caller draws in a font that surely has them.
[[nodiscard]] inline bool draws(const juce::Font& font, const juce::String& text) {
#if JUCE_VERSION >= 0x080000
    return font.findSuitableFontForText(text).getTypefacePtr() == font.getTypefacePtr();
#else
    (void)font;
    (void)text;
    return false;
#endif
}

} // namespace afterglow::juce_adapter::detail::compat
