/// @file FloatWithHost.h
/// Keeps the SDK's own windows reachable in Pro Tools. It floats plugin windows above ordinary
/// ones while it is the active app, so a window opened from a plugin would open behind it, and
/// the click that opened it would look dead. Internal to the windows.
#pragma once

#include <functional>

namespace afterglow::juce_adapter::detail {

/// Whether this binary runs in a host that floats plugin windows: Pro Tools, in any format.
bool hostFloatsPlugins();

/// Floats a window with its host: above everything while the host is the active app, and an
/// ordinary window while another is, since activating can go through the browser, which it must
/// not cover. In any other host it does nothing. Message thread only.
class FloatWithHost final : private juce::Timer {
  public:
    /// window must outlive this. The two questions are the build's own; tests give theirs.
    explicit FloatWithHost(juce::TopLevelWindow& window,
                           std::function<bool()> hostFloats = hostFloatsPlugins,
                           std::function<bool()> hostInFront = juce::Process::isForegroundProcess);
    ~FloatWithHost() override;

    /// The window is about to be shown, by a click in the host.
    void opening();
    /// Follows the host in and out of the foreground; stops once the window is hidden.
    void follow();
    bool isFollowing() const noexcept { return isTimerRunning(); }

  private:
    void timerCallback() override { follow(); }

    juce::TopLevelWindow& window_;
    std::function<bool()> hostFloats_, hostInFront_;
};

} // namespace afterglow::juce_adapter::detail
