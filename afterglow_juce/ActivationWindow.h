/// @file ActivationWindow.h
/// The activation screens in a window of their own, for a "Licence..." menu item in a
/// standalone app or a plugin's own menu.
#pragma once

namespace afterglow::juce_adapter {

/// A top-level window holding an ActivationComponent. Own it where the controller's owner
/// lives (the AudioProcessor, or the app), so it closes with them: a window left open after
/// the last plugin instance closes would run code from a binary the host may unload.
/// The customer may resize it between kMinWidth by kMinHeight and kMaxWidth by kMaxHeight; the
/// screens lay themselves out at any size in between.
/// Message thread only.
class ActivationWindow final : public juce::DocumentWindow {
  public:
    /// The screens' size when the plugin chooses none.
    static constexpr int kWidth = 520;
    static constexpr int kHeight = 500;
    /// The smallest and largest the screens may be: every screen fits the smallest.
    static constexpr int kMinWidth = 440;
    static constexpr int kMinHeight = 380;
    static constexpr int kMaxWidth = 960;
    static constexpr int kMaxHeight = 800;

    /// Made hidden: open() shows it. controller must outlive the window. Without a title, it has
    /// the plugin's name and "licence", in the screens' language when it opens.
    explicit ActivationWindow(LicenseController& controller, const juce::String& title = {});
    ~ActivationWindow() override;

    ActivationWindow(const ActivationWindow&) = delete;
    ActivationWindow& operator=(const ActivationWindow&) = delete;

    /// Shows the window in front, centred the first time; again later, where it was left, at
    /// the size it was left. In Pro Tools, which floats plugin windows, it floats above the
    /// plugin while Pro Tools is in front.
    void open();
    /// The close button hides the window; open() shows it again.
    void closeButtonPressed() override;
    /// The screens' size, kept within the limits: before the first open(), the size it opens
    /// at.
    void setScreenSize(int width, int height);
    /// The plugin's look (ActivationComponent::setBranding()), on the window around the
    /// screens too.
    void setBranding(Branding branding);
    /// The screens inside, to set their page opener or clipboard.
    ActivationComponent& screens() noexcept { return *screens_; }

  private:
    /// Sets the limits for the screens: JUCE applies them to the window with its native frame,
    /// which Windows reports even while hidden and macOS once shown, so the frame is added.
    void applyLimits();

    /// Without a title from the plugin: the screens' own, translated.
    void nameItself();

    const bool titled_;
    ActivationComponent* screens_; // owned by the window, as its content
    bool placed_ = false;
    detail::FloatWithHost float_{*this};
    detail::WindowOpening opening_{*screens_};
};

} // namespace afterglow::juce_adapter
