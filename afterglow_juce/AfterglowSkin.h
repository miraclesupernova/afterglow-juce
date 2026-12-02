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
    0xFF15122B, // bg
    0xFF211C3D, // surface
    0xFF2D2752, // raised
    0xFF1A1633, // sunken
    0xFF3A3363, // line
    0xFF110E24, // side
    0xFFF7F2EC, // text
    0xFFB9B1D0, // muted
    0xFF8E86A8, // subtle
    0xFFFFC062, // primary
    0xFFFFCB7A, // primary-hover
    0xFFF5B250, // primary-active
    0xFF2A1505, // on-primary
    0xFFFFC062, // accent
    0xFFFFC062, // focus
    0xFF1A0F2E, // on-grad
    0xFF94E8B6, // ok-fg
    0xFF163A2E, // ok-bg
    0xFF9AD8F8, // info-fg
    0xFF1B2F4D, // info-bg
    0xFFFFDC8A, // warn-fg
    0xFF43361A, // warn-bg
    0xFFFFA6C2, // bad-fg
    0xFF47192E, // bad-bg
    0xFFC9C1DC, // neutral-fg
    0xFF2D2752, // neutral-bg
    0xFFFFC062, // test-stripe
    0xFFF5B250, // test-stripe-alt
    0xFF2A1505, // test-ink
    0xFF9AD8F8, // code-key
    0xFFFFC062, // code-string
    0xFFEE7FAE  // code-number
};

/// The light theme, designed in parallel (never an inverted dark).
inline constexpr Palette kLight{
    0xFFFBF6F0, // bg
    0xFFFFFFFF, // surface
    0xFFF1E9E0, // raised
    0xFFF7F1EA, // sunken
    0xFFE3D9CE, // line
    0xFFF4EDE4, // side
    0xFF1D1838, // text
    0xFF635C7A, // muted
    0xFF8A839C, // subtle
    0xFF1D1838, // primary
    0xFF2D2752, // primary-hover
    0xFF110E24, // primary-active
    0xFFFBF6F0, // on-primary
    0xFFB8481C, // accent
    0xFFB8481C, // focus
    0xFF1D1838, // on-grad
    0xFF17663A, // ok-fg
    0xFFDDF4E5, // ok-bg
    0xFF155A86, // info-fg
    0xFFDDEEFB, // info-bg
    0xFF8A5A00, // warn-fg
    0xFFFBEFD2, // warn-bg
    0xFFA3214F, // bad-fg
    0xFFFBE1EA, // bad-bg
    0xFF5A5370, // neutral-fg
    0xFFF1E9E0, // neutral-bg
    0xFFFFC062, // test-stripe
    0xFFF5B250, // test-stripe-alt
    0xFF2A1505, // test-ink
    0xFF155A86, // code-key
    0xFFB8481C, // code-string
    0xFFA3214F  // code-number
};

/// Corner radii, in logical pixels.
inline constexpr float kRadiusChip = 6.0F;
inline constexpr float kRadiusInput = 12.0F;
inline constexpr float kRadiusCard = 20.0F;
inline constexpr float kRadiusPill = 999.0F;

} // namespace afterglow::juce_adapter::skin
