/// @file Icons.h
/// The licence window's icons (Lucide, ISC: third_party/lucide) and its spinner, drawn as
/// stroked paths at any size, for the skin and for a plugin's own LookAndFeel.
#pragma once

namespace afterglow::juce_adapter {

/// An icon of the licence window.
enum class Icon {
    Empty,
    Alert,
    Bag,
    Check,
    Clock,
    Copy,
    Download,
    External,
    FileDown,
    FileUp,
    Key,
    Refresh,
    Trash,
    User,
    Users,
    Warn,
    Wave,
    WifiOff,
    XCircle,
};

/// The icon's outline on its 24 by 24 grid, unstroked.
const juce::Path& iconPath(Icon icon);

/// Strokes the icon into a square box (16 or 14 pixels for a button) in colour, its line
/// strokeWidth wide on the 24-unit grid (1.75 is the design's), round joins and caps.
void drawIcon(juce::Graphics& g, Icon icon, juce::Rectangle<float> box, juce::Colour colour,
              float strokeWidth = 1.75F);

namespace detail {

/// The spinner in a square box: a ring at a quarter of colour's opacity and a quarter arc in
/// colour, turned by angle (radians). One turn takes kSpinnerTurnMs.
void drawSpinner(juce::Graphics& g, juce::Rectangle<float> box, juce::Colour colour, float angle);
inline constexpr int kSpinnerTurnMs = 1100;

/// Whether the computer asks apps to keep motion down (macOS's Reduce motion, Windows' "Show
/// animations" turned off): the spinner stands still then. False where it can't be read.
bool prefersReducedMotion();

} // namespace detail

} // namespace afterglow::juce_adapter
