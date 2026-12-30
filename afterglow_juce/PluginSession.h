/// @file PluginSession.h
/// One plugin instance's audio permission, latched from the binary's LicenseController.
///
/// It may turn audio on while running (the customer activates). Denials take effect for
/// instances created afterwards, except a lost floating lease, which mutes a
/// running instance after kLostLeaseCapMs and only while the transport is stopped.
/// It owns its handle to the controller, so lifetime is never the processor's problem, and it
/// registers no listener: audioEnabled() reads the controller's lock-free published state.
///
/// Use:
///
///     void prepareToPlay(double sampleRate, int) override {
///         session_.prepare();
///         gate_.prepare(sampleRate);
///     }
///     void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override {
///         // ... process ...
///         gate_.process(buffer,
///         session_.audioEnabled(PluginSession::transportPlaying(getPlayHead())));
///     }
#pragma once

#include <afterglow/license_state.hpp>

namespace afterglow::juce_adapter {

/// Create one per AudioProcessor (any thread). Call audioEnabled() from processBlock.
class PluginSession {
  public:
    PluginSession() : session_(startSession(controller_->published())) {}

    PluginSession(const PluginSession&) = delete;
    PluginSession& operator=(const PluginSession&) = delete;

    /// Call from prepareToPlay: starts the controller (once per binary). Not from the
    /// constructor, which hosts call while scanning.
    void prepare() { controller_->start(); }

    /// Audio thread, once per block: lock-free and allocation-free. Only the audio thread may
    /// call it (it updates the latch). transportPlaying comes from transportPlaying().
    [[nodiscard]] bool audioEnabled(bool transportPlaying) noexcept {
        session_ = refreshSession(session_, controller_->published(),
                                  SessionInput{LicenseController::nowMs(), transportPlaying});
        return sessionAudioEnabled(session_);
    }

    /// Whether the host's transport is playing. Unknown counts as playing: a host that reports
    /// no transport (a live rig) is never muted for being "stopped".
    static bool transportPlaying(juce::AudioPlayHead* playHead) noexcept {
        if (playHead == nullptr) {
            return true;
        }
        const auto position = playHead->getPosition();
        return !position.hasValue() || position->getIsPlaying() || position->getIsRecording();
    }

    /// The shared controller, for the editor (message thread).
    LicenseController& controller() noexcept { return *controller_; }

  private:
    juce::SharedResourcePointer<LicenseController> controller_;
    Session session_;
};

} // namespace afterglow::juce_adapter
