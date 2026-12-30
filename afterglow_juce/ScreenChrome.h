/// @file ScreenChrome.h
/// What the SDK's windows share around their own bodies: the frame's measures, the logo tile
/// and the eyebrow over the headline, the "Powered by Afterglow" line, and the boxes and
/// shadows. Internal to the windows.
#pragma once

namespace afterglow::juce_adapter {

namespace detail {

/// A window's spacing at its size: the compact frame at 440 by 380, the roomy one from 520
/// by 500, in between in proportion. The headline's y follows the size, never the state.
struct ScreenFrame {
    int pad = 24, headerGap = 18, footer = 52, footerGap = 14, section = 16, row = 9;
    int top = 24;   ///< Above the logo.
    int logo = 46;  ///< The logo tile's side.
    int tabs = 36;  ///< The segmented control's height.
    int cardX = 16; ///< A panel's padding: at its sides, above and below its words.
    int cardTop = 14, cardBottom = 16;
    bool tight = false;   ///< tightened(): the body is too tall for the window otherwise.
    bool compact = false; ///< Nearer the smallest size than the default: smaller text, no "or".
    juce::Rectangle<int> body;
};

ScreenFrame screenFrame(const Theme& theme, int width, int height, int maxColumn);
/// f with its body's parts closer together, for a body too tall for it.
ScreenFrame tightened(ScreenFrame f);

/// The product's name and version: the branding's, else the plugin build's own, else empty.
juce::String productNameOf(const Branding& branding);
juce::String productVersionOf(const Branding& branding);
/// "Meridian · version 1.3.2", or whichever of the two there is.
juce::String eyebrowWords(const Branding& branding, const ScreenText& text);

/// Whether pluginConfig() has a test publishable key: this build is no customer's.
bool isTestBuild();

/// "Test mode" in a small outlined box, for a build with a test key. The theme gives its colours,
/// but it stays readable whatever they are, and its size is its own.
class TestModeMark : public ScreenLabel {
  public:
    TestModeMark();
    static constexpr int kHeight = 18;
    /// The width its words take.
    int bestWidth() const;
    void paint(juce::Graphics& g) override;

  private:
    juce::Font font() const;
};

/// The eyebrow and the headline, beside a logo tile at the frame's top left, and mark after the
/// eyebrow's words when it shows. Returns the tile.
juce::Rectangle<int> placeHeader(const ScreenFrame& f, int width, ScreenLabel& eyebrow,
                                 ScreenLabel& headline, TestModeMark* mark = nullptr);

/// The logo tile: the first logo there is (Logo.h), else the name's first letter. It is worked
/// out once for a tile and its pixels, until the branding changes: painting draws it again
/// rather than choosing and measuring every time.
class LogoTile {
  public:
    /// The branding changed: its logo, name or typeface may differ.
    void reset() { px_ = 0; }
    void paint(juce::Graphics& g, juce::Rectangle<float> tile, const SkinLookAndFeel& skin,
               const Branding& branding);

  private:
    void layOut(juce::Rectangle<float> tile, int px, const SkinLookAndFeel& skin,
                const Branding& branding);

    /// The build's embedded logo, made once per window; the plugin's icon at the size last
    /// drawn.
    std::shared_ptr<const juce::Drawable> buildLogo_ = buildLogo();
    juce::Image icon_;
    int iconPx_ = 0;
    int px_ = 0; ///< 0: not worked out.
    juce::Rectangle<float> tile_;
    LogoChoice logo_;
    juce::GlyphArrangement letter_; ///< The monogram, placed in the tile.
};

/// A round badge at a logo tile's bottom right, in tone: an icon, or a spinner at angle.
void paintBadge(juce::Graphics& g, juce::Rectangle<float> tile, const Theme& theme,
                juce::Colour tone, Icon icon, std::optional<float> spinner = std::nullopt);

/// "Powered by Afterglow", its name a link: three parts, so a translation may put the name
/// anywhere in the sentence.
class PoweredByLine {
  public:
    PoweredByLine() = default;
    /// Adds the parts to a window, which must outlive this or go with it.
    void addTo(juce::Component& window);
    void setVisible(bool visible);
    void setText(const ScreenText& text);
    void applyColours(const SkinLookAndFeel& skin);
    /// Puts it with its right edge at right, its link linkHeight tall from y. Returns its left.
    int place(int right, int y, int linkHeight);
    PoweredByLink link;

  private:
    ScreenLabel before_{TextRole::Caption, true}, after_{TextRole::Caption, true};
};

/// Where a notice's words go beside its icon, from the notice's left edge and to its right one,
/// and its icon's side.
inline constexpr int kNoticeWordsX = 46, kNoticePadX = 15, kNoticeIcon = 19;
/// A notice in a status tone with an icon at its top left, pad down, for words beside it.
void paintToneBox(juce::Graphics& g, juce::Rectangle<int> area, const Theme& theme,
                  const Theme::Tone& tone, Icon icon, int pad = 13);
/// A shadow under a window's buttons, where the theme gives them one: the design has none.
void paintButtonShadows(juce::Graphics& g, const juce::Component& window, const Theme& theme);

} // namespace detail
} // namespace afterglow::juce_adapter
