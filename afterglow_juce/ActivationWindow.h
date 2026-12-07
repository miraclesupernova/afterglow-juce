/// @file ActivationWindow.h
/// The activation screens in a window of their own, for a "Licence..." menu item in a
/// standalone app or a plugin's own menu.
#pragma once

namespace afterglow::juce_adapter {

/// A top-level window holding an ActivationComponent. Own it where the controller's owner
/// lives (the AudioProcessor, or the app), so it closes with them: a window left open after
/// the last plugin instance closes would run code from a binary the host may unload.
/// Message thread only.
class ActivationWindow final : public juce::DocumentWindow {
  public:
    static constexpr int kWidth = 480;
    static constexpr int kHeight = 400;

    /// Made hidden: open() shows it. controller must outlive the window.
    explicit ActivationWindow(LicenseController& controller, const juce::String& title = "Licence");
    ~ActivationWindow() override;

    ActivationWindow(const ActivationWindow&) = delete;
    ActivationWindow& operator=(const ActivationWindow&) = delete;

    /// Shows the window in front, centred the first time; again later, where it was left.
    void open();
    /// The close button hides the window; open() shows it again.
    void closeButtonPressed() override;
    /// The screens inside, to set their page opener or clipboard.
    ActivationComponent& screens() noexcept { return *screens_; }

  private:
    ActivationComponent* screens_; // owned by the window, as its content
    bool placed_ = false;
};

} // namespace afterglow::juce_adapter
