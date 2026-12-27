/// @file FeedbackWindow.h
/// The feedback form in a window of its own, and PluginFeedback, which is all a plugin needs:
///
///     // In the AudioProcessor.
///     afterglow::juce_adapter::PluginFeedback feedback_;
///
///     // From a menu item or a button (message thread).
///     feedback_.open();
#pragma once

#include "FeedbackComponent.h"

#include <memory>

namespace afterglow::juce_adapter {

/// A top-level window holding a FeedbackComponent. Own it where the outbox's owner lives (the
/// AudioProcessor, or the app), after the outbox, so it closes with them: a window left open
/// after the last plugin instance closes would run code from a binary the host may unload.
/// Message thread only.
class FeedbackWindow final : public juce::DocumentWindow {
  public:
    static constexpr int kMaxWidth = 960;
    static constexpr int kMaxHeight = 800;

    /// Made hidden: open() shows it. outbox must outlive the window.
    explicit FeedbackWindow(FeedbackOutbox& outbox, const juce::String& title = "Send feedback");
    ~FeedbackWindow() override;

    FeedbackWindow(const FeedbackWindow&) = delete;
    FeedbackWindow& operator=(const FeedbackWindow&) = delete;

    /// Shows the window in front with the keyboard in the message, centred the first time;
    /// again later, where and at the size it was left. In Pro Tools, which floats plugin
    /// windows, it floats above the plugin while Pro Tools is in front.
    void open();
    /// The close button hides the window, as Esc and Done do; a message on its way goes on.
    void closeButtonPressed() override;
    /// Hands the keyboard on to the form.
    void focusGained(FocusChangeType cause) override;
    /// The plugin's look, on the window around the form too.
    void setBranding(Branding branding);
    /// The form inside, to set its words, link opener or clipboard.
    FeedbackComponent& form() noexcept { return *form_; }

  private:
    void applyLimits();

    FeedbackComponent* form_; // owned by the window, as its content
    bool placed_ = false;
    detail::FloatWithHost float_{*this};
    detail::WindowOpening opening_{*form_};
};

/// Feedback for one plugin instance: the outbox, and the window once it is first opened. Make
/// it a member of the AudioProcessor, where it outlives every editor: making one does nothing,
/// so a host's scan is unaffected. Everything but making it is for the message thread.
class PluginFeedback {
  public:
    PluginFeedback() = default;
    /// With ports of the plugin's own (FeedbackPorts).
    explicit PluginFeedback(FeedbackPorts ports) : outbox_(std::move(ports)) {}
    PluginFeedback(const PluginFeedback&) = delete;
    PluginFeedback& operator=(const PluginFeedback&) = delete;

    /// Opens the window, or brings it to the front.
    void open();
    /// The plugin's look and words, for the window; at any time.
    void setBranding(Branding branding);
    void setText(std::shared_ptr<const ScreenText> text);
    /// The draft and the sending, for a FeedbackComponent in the plugin's own editor.
    FeedbackOutbox& outbox() noexcept { return outbox_; }
    /// The window, made hidden when there is none yet.
    FeedbackWindow& window();

  private:
    FeedbackOutbox outbox_;
    Branding branding_;
    std::shared_ptr<const ScreenText> text_;
    std::unique_ptr<FeedbackWindow> window_; // after outbox_, so it goes first
};

} // namespace afterglow::juce_adapter
