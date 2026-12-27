/// @file ScreenParts.h
/// The licence window's own parts beyond JUCE's buttons and fields: words in the design's line
/// heights (with a bold name or a monospaced ID inside), the segmented control and the
/// confirm sheet. Internal to the window; each paints with the SkinLookAndFeel's theme.
#pragma once

namespace afterglow::juce_adapter {
class ActivationComponent;
class FeedbackComponent;
} // namespace afterglow::juce_adapter

/// The window's own parts and helpers: not the SDK's API, and they may change in any release.
namespace afterglow::juce_adapter::detail {

/// The skin a part paints with: its window's (the ActivationComponent or FeedbackComponent
/// around it), else its own
/// LookAndFeel if that is a SkinLookAndFeel, else the neutral dark one.
const SkinLookAndFeel& skinOf(const juce::Component& c);
/// The theme of skinOf(c).
const Theme& themeOf(const juce::Component& c);

/// The lines of what a trial includes: 20 of text and 5 apart, a tick before each.
inline constexpr int kTickPitch = 25;

/// A label in one of the window's text roles, at the role's line height, wrapped or on one
/// ellipsised line. Spans may set a part in another role (a name in bold, an ID monospaced);
/// getText() is the words as read.
class ScreenLabel : public juce::Label {
  public:
    struct Span {
        juce::String text;
        TextRole role;
    };
    explicit ScreenLabel(TextRole role = TextRole::Body, bool oneLine = false);

    void setRole(TextRole role);
    TextRole role() const noexcept { return role_; }
    /// The words, each part in its role (the rest in the label's own).
    void setSpans(std::vector<Span> spans);
    /// The words in one role.
    void setWords(const juce::String& words);
    /// Centres each line rather than starting it at the left.
    void setCentred(bool centred);
    /// Draws each line this many pixels apart rather than the role's line height.
    void setLinePitch(int pitch);
    /// The height the words take at width: whole lines, at least one.
    int heightFor(int width) const;
    /// Where each paragraph (the words after a newline) starts at width: its first line's top,
    /// from the label's.
    std::vector<int> paragraphTops(int width) const;
    /// The widest line's width, on one line each.
    int naturalWidth() const;
    /// What a screen reader reads in place of the words (a code spelled out); empty: the
    /// words. juce::Label's own reader takes the words whatever its title says.
    void setSpokenTitle(const juce::String& spoken);
    void paint(juce::Graphics& g) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

  private:
    juce::AttributedString layoutText(float width) const;
    juce::String spokenText() const { return spoken_.isNotEmpty() ? spoken_ : getText(); }
    TextRole role_;
    bool oneLine_;
    bool centred_ = false;
    int pitch_ = 0;
    std::vector<Span> spans_;
    juce::String spoken_;
};

/// The segmented control: one tab stop, arrow keys between the segments, a click on one
/// picks it. Its segments are radio buttons to a screen reader.
class SegmentedControl : public juce::Component {
  public:
    SegmentedControl();
    ~SegmentedControl() override;
    /// The segments' words. Keeps the selected index, within the new count: a caller whose
    /// segments changed picks again.
    void setSegments(const juce::StringArray& names);
    int selected() const noexcept { return selected_; }
    /// Picks a segment; onChange is called when the pick changes and notify is true.
    void select(int index, bool notify = false);
    std::function<void(int)> onChange;

    void paint(juce::Graphics& g) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    void focusGained(FocusChangeType cause) override;
    void focusLost(FocusChangeType cause) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

  private:
    class Segment;
    juce::Rectangle<float> segmentBounds(int index) const;
    int segmentAt(juce::Point<int> p) const;
    std::vector<std::unique_ptr<Segment>> segments_;
    int selected_ = 0;
    int hover_ = -1;
};

/// A text field that keeps its hint until something is typed, on as many lines as it needs:
/// JUCE's own is one line, and goes as soon as the field has the keyboard.
class HintedEditor : public juce::TextEditor {
  public:
    using juce::TextEditor::TextEditor;
    void setHint(const juce::String& hint);
    void paintOverChildren(juce::Graphics& g) override;

  private:
    juce::String hint_;
};

/// The confirm sheet over the whole window: a flat scrim, the sheet with its title, words,
/// Cancel and the confirming button. Cancel has the focus first, so Enter cancels; Esc
/// cancels; Tab stays inside. A dialog to a screen reader.
class ConfirmSheet : public juce::Component {
  public:
    ConfirmSheet();
    /// Its words and the confirming button's.
    void setWords(const juce::String& title, const juce::String& body, const juce::String& cancel,
                  const juce::String& confirm);
    /// Shows it and puts the focus on Cancel.
    void open();
    void close();
    std::function<void()> onConfirm, onCancel;

    juce::TextButton& cancelButton() noexcept { return cancel_; }
    juce::TextButton& confirmButton() noexcept { return confirm_; }
    /// The sheet's own bounds, inside the window.
    juce::Rectangle<int> sheetBounds() const noexcept { return sheet_; }
    /// A focus to draw where no window holds one (previewScreens()).
    juce::Component* previewFocus = nullptr;

    void paint(juce::Graphics& g) override;
    void paintOverChildren(juce::Graphics& g) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

  private:
    ScreenLabel title_{TextRole::Title}, body_{TextRole::Body};
    juce::TextButton cancel_, confirm_;
    juce::Rectangle<int> sheet_;
};

} // namespace afterglow::juce_adapter::detail
