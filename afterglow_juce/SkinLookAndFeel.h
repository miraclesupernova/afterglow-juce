/// @file SkinLookAndFeel.h
/// The licence window's design in the plugin's theme (Theme.h) and typefaces: buttons by their
/// ButtonRole, with an icon and a small size where the window gives them one; text fields with
/// their focus, error and disabled states; tick boxes; the keyboard focus ring. The window uses
/// it unless the plugin gives the component its own LookAndFeel. A plugin that wants more
/// subclasses it and overrides what it draws differently.
#pragma once

#include "Icons.h"
#include "Theme.h"

namespace afterglow::juce_adapter {

/// What a piece of text is in the window, so the skin, not each screen, picks its type.
enum class TextRole {
    Headline, ///< The state, 20/26 semibold.
    Code,     ///< The sign-in code, 33/43 monospaced semibold.
    Body,     ///< Paragraphs, list lines, field text: 14/20.
    Caption,  ///< Captions, hints, errors: 13/19.
    Section,  ///< A group's title, 14/20 semibold.
    Title,    ///< The confirm sheet's and the drop overlay's title, 17/24 semibold.
    Eyebrow,  ///< The product and version over the headline, 13/19.
    Mono,     ///< Serials, licence IDs and error codes, 14 monospaced.
    Strong,   ///< A name in a sentence, 14/20 semibold.
};

/// How a button looks. The window gives each of its buttons one, and one primary at most.
enum class ButtonRole {
    Primary,      ///< The state's main action: filled with the accent.
    Secondary,    ///< Other actions: a glass fill and an outline.
    Danger,       ///< Secondary, its words in the bad tone (Remove from this computer).
    DangerFilled, ///< Filled with the danger colour: Remove, in the confirm sheet.
    Link,         ///< Words in the link colour, underlined, at least 32 pixels tall to hit.
};

/// Gives a button its role, kept in its properties for any LookAndFeel to read.
void setButtonRole(juce::Button& button, ButtonRole role);
/// A button's role: secondary unless one was set.
ButtonRole buttonRole(const juce::Button& button);
/// Gives a button an icon before its words.
void setButtonIcon(juce::Button& button, Icon icon);
Icon buttonIcon(const juce::Button& button);
/// Makes a button small: 32 pixels tall, with less room at its sides.
void setButtonSmall(juce::Button& button, bool small);
bool buttonSmall(const juce::Button& button);
/// Shows the spinner in place of a button's icon while its action runs.
void setButtonBusy(juce::Button& button, bool busy);
bool buttonBusy(const juce::Button& button);
/// Where a busy button's spinner stands, 0 to 1 of a turn, for a window that steps it itself. A
/// button never given one turns by the computer's clock.
void setSpinnerTurn(juce::Button& button, float turn);
/// Puts a text field in its error state: its outline in the bad tone.
void setFieldError(juce::TextEditor& field, bool error);
bool fieldError(const juce::TextEditor& field);

/// Colours, shapes and type from a theme and the plugin's typefaces.
class SkinLookAndFeel : public juce::LookAndFeel_V4 {
  public:
    /// The neutral dark theme, in the system's typefaces.
    SkinLookAndFeel();
    /// The branding's theme (themeFor()) and typefaces. Only the typefaces are kept: none of
    /// the branding's logo, painter or callbacks (or what they hold) lives on in it.
    explicit SkinLookAndFeel(const Branding& branding);
    /// A theme of the plugin's own, with the branding's typefaces.
    SkinLookAndFeel(const Theme& theme, const Branding& branding);
    /// SDK 0.9.1's palette: the neutral theme of its lightness, with its colours in their
    /// slots.
    explicit SkinLookAndFeel(const skin::Palette& palette);

    /// The theme in use, for components that paint themselves.
    const Theme& theme() const noexcept { return theme_; }
    /// The theme in SDK 0.9.1's palette slots.
    const skin::Palette& palette() const noexcept { return palette_; }
    /// The typefaces in use.
    const Branding::Fonts& fonts() const noexcept { return fonts_; }

    /// The font for a role, on every JUCE version the module supports (JuceCompat.h).
    [[nodiscard]] juce::Font font(TextRole role) const;
    /// The window's font at a size and weight (400, 500 or 600), in body's typeface.
    [[nodiscard]] juce::Font uiFont(float size, int weight) const;
    /// The monospaced font at a size and weight.
    [[nodiscard]] juce::Font monoFont(float size, int weight = 400) const;
    /// The font of a button's words, by its role and size.
    [[nodiscard]] juce::Font buttonFont(const juce::Button& button) const;
    /// The line height a role is laid out at, at the window's default size.
    [[nodiscard]] static int lineHeight(TextRole role);
    /// The line height a role is laid out at now: a little less when compact.
    [[nodiscard]] int linePitch(TextRole role) const;

    /// The window is near its smallest: the text is drawn half a pixel smaller, on tighter
    /// lines. True if that changed.
    bool setCompact(bool compact) noexcept {
        const bool changed = compact != compact_;
        compact_ = compact;
        return changed;
    }
    bool compact() const noexcept { return compact_; }

    /// The words are Japanese (ScreenText::japanese()): text is drawn in the system's Japanese
    /// typeface, unless the plugin's own (Branding::fonts) has kana. On JUCE 7, always.
    void setJapanese(bool japanese) noexcept { japanese_ = japanese; }

    /// Whether focus rings show: after a key is used, not after a click.
    void setFocusVisible(bool visible) { focusVisible_ = visible; }
    bool focusVisible() const noexcept { return focusVisible_; }
    /// Draws the keyboard focus ring outside bounds, which have corner radius: a 2-pixel gap
    /// in gap (transparent: what is under it shows), then a 2-pixel ring in the focus colour.
    virtual void drawFocusRing(juce::Graphics& g, juce::Rectangle<float> bounds, float radius,
                               juce::Colour gap) const;
    /// The corner radius of a control's focus ring: its own.
    float focusRadius(const juce::Component& control) const;

    juce::Font getTextButtonFont(juce::TextButton& button, int buttonHeight) override;
    int getTextButtonWidthToFitText(juce::TextButton& button, int buttonHeight) override;
    void drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour& fill,
                              bool highlighted, bool down) override;
    void drawButtonText(juce::Graphics& g, juce::TextButton& button, bool highlighted,
                        bool down) override;
    void drawToggleButton(juce::Graphics& g, juce::ToggleButton& button, bool highlighted,
                          bool down) override;
    void changeToggleButtonWidthToFitText(juce::ToggleButton& button) override;
    void fillTextEditorBackground(juce::Graphics& g, int width, int height,
                                  juce::TextEditor& editor) override;
    void drawTextEditorOutline(juce::Graphics& g, int width, int height,
                               juce::TextEditor& editor) override;

  private:
    void setColours();
    void drawLink(juce::Graphics& g, juce::TextButton& button, bool lit);

    Theme theme_;
    Branding::Fonts fonts_;
    skin::Palette palette_;
    juce::Font withJapanese(const juce::Font& font, float size, int weight) const;
    bool focusVisible_ = false;
    bool japanese_ = false;
    bool compact_ = false;
};

} // namespace afterglow::juce_adapter
