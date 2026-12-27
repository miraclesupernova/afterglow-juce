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

/// How a surface catches the window's light: a gradient from its top to its foot, and one along
/// its rim. It belongs to one of the theme's plain colours, and is drawn for as long as that
/// colour is the one it was made for (of): a colour the plugin changes is drawn as given, flat.
struct ThemeGlass {
    juce::Colour of;                ///< The plain colour this stands for.
    juce::Colour top, bottom;       ///< The fill's gradient; see-through, so the light shows.
    juce::Colour rimTop, rimBottom; ///< The rim's: rimTop at the top, rimBottom from 45% down.
};

/// The licence window's tokens. Plain values: change any of them after derivation
/// (Branding::adjustTheme) and the window draws with the change. A Theme made without
/// deriving one is the neutral dark theme, deriveTheme(Branding::Appearance::Dark)'s.
struct Theme {
    /// A status tone: its foreground (icons, badges, words), its fill, and its outline; the
    /// light it throws on the window from behind the logo (transparent: none), and its fill as
    /// the window draws it.
    struct Tone {
        juce::Colour fg, bg, line;
        juce::Colour light{};
        ThemeGlass glass{};
    };
    /// Corner radii, in logical pixels.
    struct Radii {
        float sheet = 18, card = 14, logo = 13, track = 12, control = 11, segment = 0, checkbox = 6,
              meter = 4, dropOverlay = 14, smallControl = 10;
    };
    /// Control sizes, in logical pixels, at the window's default size: its smallest draws the
    /// logo 4 smaller and the tabs 2 lower.
    struct Controls {
        int buttonHeight = 36, smallButtonHeight = 32, buttonPadX = 15, smallButtonPadX = 12;
        int fieldHeight = 38, fieldPadX = 13;
        int segmentedHeight = 36, segmentedInset = 0;
        int checkbox = 18, rowMinHeight = 32, logo = 46, badge = 23;
        int icon = 16, smallIcon = 16, iconGap = 8;
    };
    /// Type sizes, in logical pixels, at the window's default size: its smallest draws the text
    /// half a pixel smaller. The line heights are the layout's.
    struct Type {
        float headline = 20, code = 33, title = 17, section = 14, body = 14, button = 14,
              smallButton = 13.5F, segment = 14, caption = 13, mono = 14;
    };
    /// The window's frame at one size: its padding and the gaps of its rhythm.
    struct Frame {
        int pad = 24;       ///< At the window's sides.
        int headerGap = 18; ///< Under the logo, above the body.
        int footer = 52;    ///< The foot's height, its rule included.
        int footerGap = 14; ///< Above the foot.
        int section = 16;   ///< Between groups.
        int row = 9;        ///< Between rows of a group.
        int top = 24;       ///< Above the logo.
    };

    bool dark = true; ///< Light words on dark surfaces.

    juce::Colour bg{0xFF161618U};          ///< The window.
    juce::Colour surface{0xFF2D2D2FU};     ///< Cards.
    juce::Colour raised{0xFF323234U};      ///< Secondary buttons.
    juce::Colour field{0xFF0F0F10U};       ///< Text fields, tick boxes.
    juce::Colour sunken{0xFF0F0F11U};      ///< Behind the tabs and the progress bar.
    juce::Colour divider{0xFF343436U};     ///< Hairlines and card outlines.
    juce::Colour border{0xFF9B9B9DU};      ///< Controls' outlines: 3:1 on what they sit on.
    juce::Colour text{0xFFEFEEF1U};        ///< Headline, body and controls' words.
    juce::Colour text2{0xFFBEBDC0U};       ///< Captions, hints, the eyebrow.
    juce::Colour placeholder{0xFFBEBDC0U}; ///< A field's example.

    juce::Colour accent{0xFFEFEEF1U};      ///< The primary button's fill.
    juce::Colour onAccent{0xFF100C14U};    ///< Words on the accent.
    juce::Colour accentHover{0xFFF3F2F4U}; ///< The primary under the pointer, and its top.
    juce::Colour accentPress{0xFFEFEEF1U}; ///< The primary pressed, and its foot.
    juce::Colour accentText{0xFFEFEEF1U};  ///< Links and the drop outline: 4.5:1 on bg and surface.
    juce::Colour accentEdge{0xFFEFEEF1U};  ///< The primary's outline, a ticked box: 3:1 on bg.
    juce::Colour onEdge{0xFF100C14U};      ///< The tick on accentEdge.
    juce::Colour accentBg{0xFF2C2C2EU};    ///< The drop overlay's fill.
    juce::Colour focus{0xFFEFEEF1U};       ///< The keyboard focus ring.
    /// "Afterglow" in the Powered by line: accentText.
    juce::Colour link{0xFFEFEEF1U};

    Tone ok{juce::Colour(0xFF6EE3A1U),
            juce::Colour(0xFF37624AU),
            juce::Colour(0x9E6EE3A1U),
            juce::Colour(0x406EE3A1U),
            {juce::Colour(0xFF37624AU), juce::Colour(0x3D6EE3A1U), juce::Colour(0x1A6EE3A1U),
             juce::Colour(0x9E6EE3A1U), juce::Colour(0x9E6EE3A1U)}};
    Tone info{juce::Colour(0xFF98BEFEU),
              juce::Colour(0xFF44536DU),
              juce::Colour(0x9E93BBFFU),
              juce::Colour(0x4093BBFFU),
              {juce::Colour(0xFF44536DU), juce::Colour(0x3D93BBFFU), juce::Colour(0x1A93BBFFU),
               juce::Colour(0x9E93BBFFU), juce::Colour(0x9E93BBFFU)}};
    Tone warn{juce::Colour(0xFFFFC95CU),
              juce::Colour(0xFF6C5831U),
              juce::Colour(0x9EFFC95CU),
              juce::Colour(0x40FFC95CU),
              {juce::Colour(0xFF6C5831U), juce::Colour(0x3DFFC95CU), juce::Colour(0x1AFFC95CU),
               juce::Colour(0x9EFFC95CU), juce::Colour(0x9EFFC95CU)}};
    Tone bad{juce::Colour(0xFFFDA5B2U),
             juce::Colour(0xFF6C484EU),
             juce::Colour(0x9EFF9DABU),
             juce::Colour(0x40FF9DABU),
             {juce::Colour(0xFF6C484EU), juce::Colour(0x3DFF9DABU), juce::Colour(0x1AFF9DABU),
              juce::Colour(0x9EFF9DABU), juce::Colour(0x9EFF9DABU)}};
    juce::Colour dangerFill{0xFFD93A4BU}; ///< Remove, in the confirm sheet.
    juce::Colour onDanger{0xFFFFFFFFU};
    juce::Colour scrim{0xA806050AU}; ///< Over the window behind the confirm sheet.
    /// The tile behind the monogram or the waveform, when the plugin has no logo or icon: the
    /// accent's edge colour when there is an accent, else a secondary button's.
    juce::Colour logoBg{0xFF323234U};
    juce::Colour logoFg{0xFFEFEEF1U}; ///< The monogram's letter, or the waveform: 3:1 on logoBg.

    /// Shadows under the buttons and the confirm sheet: the design has none, and a plugin may
    /// add its own. (segmentShadow is no longer drawn.)
    ThemeShadow buttonShadow;
    ThemeShadow sheetShadow;
    ThemeShadow segmentShadow;
    Radii radii;
    Controls controls;
    Type type;
    Frame roomy{24, 18, 52, 14, 16, 9, 24};  ///< At the window's default size, 520 by 500.
    Frame compact{18, 12, 46, 8, 10, 7, 16}; ///< At its smallest, 440 by 380.

    /// The window's light: its colour from behind the logo while nothing is activated (after
    /// that each status tone has its own), and the accent's from the top right corner. Without
    /// a cornerLight the corner takes the logo's, fainter. Transparent: none.
    juce::Colour light{0x40FF8E6EU};
    std::optional<juce::Colour> cornerLight;
    juce::Colour sheet{0xFF2B2B2DU};      ///< The confirm sheet.
    juce::Colour dangerWell{0x4C000000U}; ///< Behind Remove's red words, so they read.
    ThemeGlass surfaceGlass{juce::Colour(0xFF2D2D2FU), juce::Colour(0x1AFFFFFFU),
                            juce::Colour(0x0BFFFFFFU), juce::Colour(0x47FFFFFFU),
                            juce::Colour(0x14FFFFFFU)};
    ThemeGlass raisedGlass{juce::Colour(0xFF323234U), juce::Colour(0x1FFFFFFFU),
                           juce::Colour(0x0FFFFFFFU), juce::Colour(0x00000000U),
                           juce::Colour(0x00000000U)};
    ThemeGlass accentGlass{juce::Colour(0xFFEFEEF1U), juce::Colour(0xFFF3F2F4U),
                           juce::Colour(0xFFEFEEF1U), juce::Colour(0x8CFFFFFFU),
                           juce::Colour(0x00FFFFFFU)};
    ThemeGlass dangerGlass{juce::Colour(0xFFD93A4BU), juce::Colour(0xFFD93A4BU),
                           juce::Colour(0xFFB92138U), juce::Colour(0x66FFFFFFU),
                           juce::Colour(0x00FFFFFFU)};
};

/// The theme for an appearance, an accent and a background, as the design derives it: a
/// background (graphite or near white unless the plugin gives one), lit from behind the logo in
/// the colour of the licence's state and from the top right in the accent's, with panels that
/// let the light through. Everything else is mixed from those: the words, the links and the
/// controls' outlines each moved toward the text until they read under every state's light. No
/// accent: the main button and the links take the text colour, and the light Afterglow's warm
/// one while nothing is activated. An accent: the words on it white or near black, whichever
/// reads; the outline the accent itself if it reaches 3:1, else the link colour. The appearance
/// is taken as given: themeFor() picks it from the background (appearanceOn()).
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

/// The pairs of the theme that read less well than WCAG 2.2 AA asks, on the plain colours and
/// under every state's light: 4.5:1 for words, 3:1 for controls' outlines, the focus ring and
/// the accent's edge. Empty when all pass. A debug build
/// logs them when the branding is set; call it in the plugin's tests.
std::vector<ContrastIssue> themeIssues(const Theme& theme);

namespace detail {
/// The brightest (darkest, on a light background) a panel gets where words can stand on it: the
/// background under light, with the panel over it.
juce::Colour litGround(const Theme& t, juce::Colour light);
/// The colours litGround() can take: nothing activated, then each status tone's light.
std::vector<juce::Colour> litGrounds(const Theme& t);
/// The words under a notice's own: quieter than the text, or the text where that would not read
/// on every notice.
juce::Colour captionColour(const Theme& t);
/// A theme in the slots of SDK 0.9.1's palette, for SkinLookAndFeel::palette().
skin::Palette paletteOf(const Theme& t);
} // namespace detail

} // namespace afterglow::juce_adapter
