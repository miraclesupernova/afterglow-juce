/// @file WindowOpening.h
/// The SDK's windows opening: what they hold fades in, rising a little, over the window's own
/// background. The window itself neither moves nor fades, so nothing depends on what the host
/// or the system makes of a see-through window. Internal to the windows.
#pragma once

namespace afterglow::juce_adapter::detail {

/// Plays the opening of one window's content. Own it in the window, after the content.
class WindowOpening : private juce::Timer {
  public:
    static constexpr double kMs = 180;
    static constexpr float kRise = 10.0F; ///< Pixels below its place it starts from.

    explicit WindowOpening(juce::Component& content) : content_(content) {}
    ~WindowOpening() override { stopTimer(); }
    WindowOpening(const WindowOpening&) = delete;
    WindowOpening& operator=(const WindowOpening&) = delete;

    /// Starts it, or, where the computer asks for less motion, has the content in place at once.
    void play();
    /// Puts the content in place: the window closed, or the opening is over.
    void finish();
    bool isPlaying() const noexcept { return isTimerRunning(); }

  private:
    void timerCallback() override;
    void show(double done);

    juce::Component& content_;
    double startedMs_ = 0;
};

} // namespace afterglow::juce_adapter::detail
