/// @file AfterglowSkin.h
/// The Accretion design tokens for the plugin's screens.
/// Generated from Afterglow's design tokens. Do not edit.
#pragma once

#include <cstdint>

namespace afterglow::juce_adapter::skin {

/// One theme's colours, as 0xAARRGGBB (juce::Colour takes them as they are).
struct Palette {
    std::uint32_t bg;
    std::uint32_t surface;
    std::uint32_t raised;
    std::uint32_t sunken;
    std::uint32_t line;
    std::uint32_t side;
    std::uint32_t text;
    std::uint32_t muted;
    std::uint32_t subtle;
    std::uint32_t primary;
    std::uint32_t primaryHover;
    std::uint32_t primaryActive;
    std::uint32_t onPrimary;
    std::uint32_t accent;
    std::uint32_t focus;
    std::uint32_t onGrad;
    std::uint32_t okFg;
    std::uint32_t okBg;
    std::uint32_t infoFg;
    std::uint32_t infoBg;
    std::uint32_t warnFg;
    std::uint32_t warnBg;
    std::uint32_t badFg;
    std::uint32_t badBg;
    std::uint32_t neutralFg;
    std::uint32_t neutralBg;
    std::uint32_t testStripe;
    std::uint32_t testStripeAlt;
    std::uint32_t testInk;
    std::uint32_t codeKey;
    std::uint32_t codeString;
    std::uint32_t codeNumber;
};

/// The lead theme.
inline constexpr Palette kDark{
    0xFF130F28, // bg
    0xFF221C40, // surface
    0xFF363051, // raised
    0xFF181431, // sunken
    0xFF332E4F, // line
    0xFF110D24, // side
    0xFFF8F4EE, // text
    0xFFBDB5D6, // muted
    0xFFA29ABD, // subtle
    0xFFFFB955, // primary
    0xFFFFCF80, // primary-hover
    0xFFE0A34B, // primary-active
    0xFF2A1505, // on-primary
    0xFFFFCB7A, // accent
    0xFFFFC062, // focus
    0xFF2A1230, // on-grad
    0xFF94E8B6, // ok-fg
    0xFF30354E, // ok-bg
    0xFF9AD8F8, // info-fg
    0xFF313356, // info-bg
    0xFFFFCB7A, // warn-fg
    0xFF3D3044, // warn-bg
    0xFFFFA6C2, // bad-fg
    0xFF3F264C, // bad-bg
    0xFFBDB5D6, // neutral-fg
    0xFF363051, // neutral-bg
    0xFFFFB95A, // test-stripe
    0xFFFFC46F, // test-stripe-alt
    0xFF2A1505, // test-ink
    0xFF9AD8F8, // code-key
    0xFFFFCB7A, // code-string
    0xFFFFA6C2  // code-number
};

/// The light theme, designed in parallel (never an inverted dark).
inline constexpr Palette kLight{
    0xFFFAF5EF, // bg
    0xFFFFFFFF, // surface
    0xFFF6F0E8, // raised
    0xFFF7F5F4, // sunken
    0xFFEBE9E7, // line
    0xFFFCFAF6, // side
    0xFF1D1838, // text
    0xFF5B5473, // muted
    0xFF696281, // subtle
    0xFFFFB955, // primary
    0xFFF7B24F, // primary-hover
    0xFFEBAA4E, // primary-active
    0xFF2A1505, // on-primary
    0xFFA83E14, // accent
    0xFFD4600F, // focus
    0xFF2A1230, // on-grad
    0xFF125C33, // ok-fg
    0xFFE4F3EB, // ok-bg
    0xFF13527A, // info-fg
    0xFFE5F1F9, // info-bg
    0xFF7A4300, // warn-fg
    0xFFFDEED6, // warn-bg
    0xFFA3214F, // bad-fg
    0xFFFCEEF3, // bad-bg
    0xFF5B5473, // neutral-fg
    0xFFF6F0E8, // neutral-bg
    0xFFFFB95A, // test-stripe
    0xFFFFC46F, // test-stripe-alt
    0xFF2A1505, // test-ink
    0xFF13527A, // code-key
    0xFFA83E14, // code-string
    0xFFA3214F  // code-number
};

/// Corner radii, in logical pixels.
inline constexpr float kRadiusChip = 8.0F;
inline constexpr float kRadiusInput = 12.0F;
inline constexpr float kRadiusCard = 18.0F;
inline constexpr float kRadiusPill = 999.0F;

} // namespace afterglow::juce_adapter::skin
