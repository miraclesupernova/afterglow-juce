/// @file ScreenPreview.h
/// Every state of the licence screens drawn to PNG files, in the plugin's branding and words,
/// for a designer to review the whole set at once, or for the plugin's own tests. Nothing is
/// asked of a server or read from the licence folder: each state is made up for the picture. A
/// build with a test publishable key has its "Test mode" mark in every one, as its window does.
///
///     juce::ScopedJuceInitialiser_GUI gui; // in a console tool; a plugin or app has it
///     afterglow::juce_adapter::previewScreens(myBranding(), juce::File("/tmp/licence-screens"));
#pragma once

#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace afterglow::juce_adapter {

class ActivationComponent;

/// What previewScreens() draws besides the branding.
struct ScreenPreviewOptions {
    /// The screens' sizes, width by height, to draw each state at. Empty: the window's default
    /// size and its smallest (ActivationWindow::kWidth, kMinWidth ...).
    std::vector<std::pair<int, int>> sizes;
    /// Pixels per logical pixel: 2 draws what a Retina screen shows.
    float scale = 2.0F;
    /// The words, a translation (ScreenText.h); the default language when null.
    std::shared_ptr<const ScreenText> text;
    /// Draw Buy and Renew, as a build with PluginConfig::buyUrl shows them.
    bool offersBuy = true;
    /// Draw the trial, as a build whose product has one (PluginConfig::offersTrial).
    bool offersTrial = true;
    /// Put before each file's name, such as "dark-", to keep two sets in one folder.
    juce::String prefix;
    /// Called on each screen before it is drawn, after setBranding() and setText(): for a
    /// plugin that also sets its own LookAndFeel on the screens.
    std::function<void(ActivationComponent&)> dress;
};

/// The states previewScreens() draws, each by the name its files start with.
juce::StringArray screenPreviewStates();

/// Makes the screens in each state (screenPreviewStates()) at each size, branded and dressed
/// as previewScreens() draws them, and gives each to visit: for a plugin's tests to check every
/// state, such as that its own LookAndFeel fits them. The screens last only as long as the call.
void forEachScreenState(
    const Branding& branding, const ScreenPreviewOptions& options,
    const std::function<void(const juce::String& state, ActivationComponent& screens)>& visit);

/// Draws every state of the screens (screenPreviewStates()) with branding into folder, made if
/// missing: one PNG a state and size, "<prefix><state>-<width>x<height>.png". Returns the files
/// written; one that couldn't be written is left out. Message thread only, in a process with
/// JUCE's GUI started.
juce::Array<juce::File> previewScreens(const Branding& branding, const juce::File& folder,
                                       const ScreenPreviewOptions& options = {});

namespace detail {
/// Shows the screens of controller, which must not have started, a made-up View: for the
/// module's own tests.
void showMadeUpView(LicenseController& controller, const View& view);
} // namespace detail

} // namespace afterglow::juce_adapter
