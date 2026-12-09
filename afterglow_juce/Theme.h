/// @file Theme.h
/// Every value the licence window draws with: its colours (surfaces, text, the accent family,
/// the status tones), shadows, corner radii, spacing, type sizes and control sizes. One theme
/// is derived from three choices, an appearance, an accent and a background (deriveTheme()),
/// and Branding adds the plugin's own colours and token changes on top (themeFor()).
/// themeIssues() checks a theme's colour pairs against WCAG 2.2 AA.
#pragma once

#include "Branding.h"

#include <optional>
#include <vector>

namespace afterglow::juce_adapter {

/// A drop shadow, as CSS's "0 1px 2px rgba(...)": its colour, blur radius and offset.
struct ThemeShadow {
    juce::Colour colour;
    int radius = 0;
    juce::Point<int> offset;
};

/// The licence window's tokens. Plain values: change any of them after derivation
/// (Branding::adjustTheme) and the window draws with the change. A Theme made without
/// deriving one is the neutral dark theme, deriveTheme(Branding::Appearance::dark)'s.
struct Theme {
    /// A status tone: its foreground (icons, badges, words), its fill, and its outline.
    struct Tone {
        juce::Colour fg, bg, line;
    };
    /// Corner radii, in logical pixels.
    struct Radii {
        float sheet = 12, card = 10, logo = 10, track = 9, control = 8, segment = 7, checkbox = 4,
              meter = 3, dropOverlay = 14;
    };
    /// Control sizes, in logical pixels.
    struct Controls {
        int buttonHeight = 36, smallButtonHeight = 32, buttonPadX = 14, smallButtonPadX = 10;
        int fieldHeight = 36, fieldPadX = 12;
        int segmentedHeight = 32, segmentedInset = 2;
        int checkbox = 16, rowMinHeight = 32, logo = 44, badge = 20;
        int icon = 16, smallIcon = 14, iconGap = 6;
    };
    /// Type sizes, in logical pixels: the line heights are the layout's.
    struct Type {
        float headline = 20, code = 32, title = 15, section = 13, body = 13, button = 13,
              smallButton = 12, segment = 12, caption = 12, mono = 13;
    };
    /// The window's frame at one size: its padding and the gaps of its rhythm.
    struct Frame {
        int pad = 24;       ///< Around the window's content.
        int headerGap = 20; ///< Under the logo, above the body.
        int footer = 52;    ///< The foot's height, its rule included.
        int footerGap = 16; ///< Above the foot.
        int section = 20;   ///< Between groups.
        int row = 12;       ///< Between rows of a group.
    };

    bool dark = true; ///< Light words on dark surfaces.

    juce::Colour bg{0xFF161618U};          ///< The window.
    juce::Colour surface{0xFF1D1D20U};     ///< Cards, the confirm sheet.
    juce::Colour raised{0xFF28282CU};      ///< Secondary buttons, the selected segment.
    juce::Colour field{0xFF111113U};       ///< Text fields, tick boxes.
    juce::Colour sunken{0xFF111113U};      ///< The segmented track, the code box.
    juce::Colour divider{0xFF2e2e33U};     ///< Hairlines and card outlines.
    juce::Colour border{0xFF74747CU};      ///< Controls' outlines: 3:1 on what they sit on.
    juce::Colour text{0xFFEDEDEFU};        ///< Headline, body and controls' words.
    juce::Colour text2{0xFFA6A6AFU};       ///< Captions, hints, the eyebrow.
    juce::Colour placeholder{0xFF8E8E97U}; ///< A field's example.

    juce::Colour accent{0xFFEDEDEFU};      ///< The primary button's fill.
    juce::Colour onAccent{0xFF111113U};    ///< Words on the accent.
    juce::Colour accentHover{0xFFD5D5D7U}; ///< The primary under the pointer.
    juce::Colour accentPress{0xFFC2C2C4U}; ///< The primary pressed.
    juce::Colour accentText{0xFFEDEDEFU};  ///< Links and the drop outline: 4.5:1 on bg and surface.
    juce::Colour accentEdge{0xFFEDEDEFU};  ///< The primary's outline, a ticked box: 3:1 on bg.
    juce::Colour onEdge{0xFF111113U};      ///< The tick on accentEdge.
    juce::Colour accentBg{0xFF2C2C2EU};    ///< The drop overlay's fill.
    juce::Colour focus{0xFFEDEDEFU};       ///< The keyboard focus ring.
    /// "Afterglow" in the Powered by line: accentText, or Afterglow's amber without an accent.
    juce::Colour link{0xFFFFC062U};

    Tone ok{juce::Colour(0xFF5FD394U), juce::Colour(0xFF12291DU), juce::Colour(0xFF2D6447U)};
    Tone info{juce::Colour(0xFF8CB6FFU), juce::Colour(0xFF15213AU), juce::Colour(0xFF3F557FU)};
    Tone warn{juce::Colour(0xFFF0C04FU), juce::Colour(0xFF2D2410U), juce::Colour(0xFF715B26U)};
    Tone bad{juce::Colour(0xFFFF8F8FU), juce::Colour(0xFF33171AU), juce::Colour(0xFF7A4143U)};
    juce::Colour dangerFill{0xFFD4343AU}; ///< Remove, in the confirm sheet.
    juce::Colour onDanger{0xFFFFFFFFU};
    juce::Colour scrim{0x8C000000U}; ///< Over the window behind the confirm sheet.
    /// The tile behind the monogram or the waveform, when the plugin has no logo or icon: the
    /// accent's edge colour when there is an accent, else a neutral.
    juce::Colour logoBg{0xFF2C2C31U};
    juce::Colour logoFg{0xFFEDEDEFU}; ///< The monogram's letter, or the waveform: 3:1 on logoBg.

    ThemeShadow buttonShadow{juce::Colour(0x59000000U), 2, {0, 1}};
    ThemeShadow sheetShadow{juce::Colour(0x8C000000U), 40, {0, 18}};
    ThemeShadow segmentShadow{juce::Colour(0x66000000U), 2, {0, 1}};
    Radii radii;
    Controls controls;
    Type type;
    Frame roomy{24, 20, 52, 16, 20, 12};   ///< At the window's default size, 520 by 500.
    Frame compact{20, 16, 48, 12, 14, 10}; ///< At its smallest, 440 by 380.
};

/// The theme for an appearance, an accent and a background, as the design derives it. No accent:
/// the neutral graphite (the text colour), with the Powered by link in Afterglow's amber. An
/// accent: on-accent white or near black, whichever reads; links and the focus ring moved
/// toward the text until they reach 4.5:1 on the background and the surface; the outline the
/// accent itself if it reaches 3:1, else the link colour; hover and pressed a step toward
/// white or black. A background: the surfaces, lines and words re-derived at the base's
/// lightness offsets in its hue, and the status fills mixed from it. The appearance is taken as
/// given: themeFor() picks it from the background (appearanceOn()).
Theme deriveTheme(Branding::Appearance appearance,
                  std::optional<juce::Colour> accent = std::nullopt,
                  std::optional<juce::Colour> background = std::nullopt);

/// The theme the screens draw with for branding: deriveTheme() from its appearance (with a
/// background, appearanceOn() it), accent and background, then each of Branding::colours in
/// its slot, then Branding::adjustTheme.
Theme themeFor(const Branding& branding);

/// The appearance whose words read on a background: dark (light words) where white reads
/// better on it than black, else light.
Branding::Appearance appearanceOn(juce::Colour background);

/// The pairs of the theme that read less well than WCAG 2.2 AA asks: 4.5:1 for words, 3:1 for
/// controls' outlines, the focus ring and the accent's edge. Empty when all pass. A debug build
/// logs them when the branding is set; call it in the plugin's tests.
std::vector<ContrastIssue> themeIssues(const Theme& theme);

namespace detail {
/// A theme in the slots of SDK 0.9.1's palette, for SkinLookAndFeel::palette().
skin::Palette paletteOf(const Theme& t);
} // namespace detail

} // namespace afterglow::juce_adapter
