/// @file FeedbackComponent.h
/// The feedback form: a user of the plugin tells its seller what's wrong, or an idea. A view of
/// a FeedbackOutbox, which holds the draft and does the sending, so the form can close at any
/// moment and nothing typed is lost. It looks as the licence window does, in the same Branding.
/// - Writing: Something's wrong or I have an idea, the message, an optional email with what
///   it's for, and what else goes with them (product and version, plugin format, host, OS).
/// - Sending: the button turns; the fields hold still; the form may close, and shows the
///   progress when it's back.
/// - Not sent: why, with the text still there. When sending can't work, an email to
///   PluginConfig::supportEmail instead (the message is on the clipboard), or a copy.
/// - Sent: thanks, and Write another.
///
/// Showing the form puts the keyboard in the message. Cmd or Ctrl with Return sends, as Return
/// in the email field does; Esc closes (onClose). Keys typed in the form never reach the host.
/// Nothing repaints while nothing moves.
///
/// Message thread only. FeedbackWindow holds one; a plugin with pages of its own adds one to
/// its editor, over an outbox its processor owns.
#pragma once

#include "FeedbackOutbox.h"
#include "ScreenChrome.h"

#include <functional>
#include <memory>

namespace afterglow::juce_adapter {

/// The feedback form, over an outbox that must outlive it.
class FeedbackComponent : public juce::Component,
                          private juce::ChangeListener,
                          private juce::Timer,
                          private juce::FocusChangeListener {
  public:
    /// The size it is drawn for, and the smallest every state fits.
    static constexpr int kWidth = 520;
    static constexpr int kHeight = 500;
    static constexpr int kMinWidth = 440;
    static constexpr int kMinHeight = 460;

    explicit FeedbackComponent(FeedbackOutbox& outbox);
    ~FeedbackComponent() override;

    /// Esc, or Done after sending: hide the form, or delete it. Called from the message loop.
    /// Without one, Done isn't shown and Esc is the host's.
    std::function<void()> onClose;

    /// The plugin's look: the licence window's Branding.
    void setBranding(Branding branding);
    /// The words to show: a translation (ScreenText.h). Null restores the default language.
    void setText(std::shared_ptr<const ScreenText> text);
    /// How a mailto: or web link is opened; the default asks the system. For a host that opens
    /// links its own way, and for tests, which must open none. Empty restores the default.
    void setLinkOpener(std::function<void(const juce::String& url)> open);
    /// Where a message is copied; the default is the system clipboard. Empty restores it.
    void setClipboard(std::function<void(const juce::String& text)> copy);

    /// Puts the keyboard where the user goes on: the message, or the thanks' button. Showing
    /// the form does it too.
    void focusFirst();
    /// The form's skin in the plugin's theme, whatever LookAndFeel the plugin set on it.
    const SkinLookAndFeel& skin() const { return *skin_; }

    void resized() override;
    void paint(juce::Graphics& g) override;
    void paintOverChildren(juce::Graphics& g) override;
    bool keyPressed(const juce::KeyPress& key) override;
    bool keyStateChanged(bool isKeyDown) override;
    void mouseDown(const juce::MouseEvent& e) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

  private:
    /// Says when the form is shown or hidden, by itself or with any parent.
    class ShowingWatcher;

    void changeListenerCallback(juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void globalFocusChanged(juce::Component* focused) override;
    void showingChanged();
    /// The fields into the outbox's draft.
    void typed();
    void send();
    void close();
    void writeEmailInstead();
    void copyMessage();
    /// Shows the outbox as it is now.
    void refresh();
    void refreshFields();
    void refreshProblem();
    void sayWhatChanged(bool hadFocus);
    void focusFirst(bool allowed);
    /// Runs the timer while something moves on screen.
    void animate();
    void applyText();
    void applyColours();
    void styleFields();

    // Layout and painting (FeedbackLook.cpp).
    void layOutForm(const detail::ScreenFrame& f);
    void layOutThanks(const detail::ScreenFrame& f);
    void paintThanks(juce::Graphics& g);

    bool thanking() const { return outbox_.state() == FeedbackOutbox::State::Sent; }
    juce::String productName() const;
    /// "Meridian 1.4.2 · VST3 · REAPER · macOS 15.2": all that is sent besides the fields.
    juce::String details() const;
    juce::String problemWords() const;
    const ScreenText& text() const { return text_ ? *text_ : ScreenText::standard(); }
    const Theme& theme() const { return skin_->theme(); }

    FeedbackOutbox& outbox_;
    std::unique_ptr<SkinLookAndFeel> skin_ = std::make_unique<SkinLookAndFeel>();
    std::shared_ptr<const ScreenText> text_;
    Branding branding_;
    detail::LogoTile logo_;

    detail::ScreenLabel eyebrow_{TextRole::Eyebrow, true}, headline_{TextRole::Headline, true};
    detail::SegmentedControl kinds_;
    detail::HintedEditor message_, email_;
    detail::ScreenLabel count_{TextRole::Caption, true}, emailNote_{TextRole::Caption};
    detail::ScreenLabel problem_{TextRole::Body}, note_{TextRole::Caption};
    detail::ScreenLabel thanks_{TextRole::Title}, thanksNote_{TextRole::Body};
    juce::TextButton send_, instead_, done_, another_;
    detail::PoweredByLine poweredBy_;
    juce::Rectangle<int> logoArea_, problemBox_, ring_;
    int footTop_ = 0;

    FeedbackOutbox::State shown_;
    FeedbackOutbox::Problem shownProblem_ = FeedbackOutbox::Problem::NoProblem;
    FeedbackOutbox::Draft synced_; ///< The draft as the fields last had it.
    juce::String supportEmail_;    ///< Asked for when there is a problem.
    bool copied_ = false;          ///< The message was copied: the problem's box says so.
    bool showing_ = false;
    bool keysLast_ = false;  ///< The last input was a key, not a click: rings show.
    double lastFrameMs_ = 0; ///< When the animation last moved.
    float turn_ = 0;         ///< The spinner's, 0 to 1.
    float ringDrawn_ = 1.0F; ///< How much of the thanks' ring and tick is drawn.
    std::function<void(const juce::String&)> opener_, copier_;
    std::unique_ptr<ShowingWatcher> watcher_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FeedbackComponent)
};

} // namespace afterglow::juce_adapter
