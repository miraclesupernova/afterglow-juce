/// @file LicenseGate.h
/// Click-free audio gate driven by PluginSession::audioEnabled().
///
/// Audio-thread only. process() never allocates, locks or throws. The gain ramps over a fixed
/// time (not one block), so it stays click-free at 32-sample buffers. It ramps up (pending ->
/// licensed, or unlicensed -> activated mid-session) and down when a pending session resolves
/// to unlicensed, or when a lost floating lease passes its cap with the transport stopped
///: never during playback of a licensed session.
#pragma once

namespace afterglow::juce_adapter {

/// Ramps gain toward 1 when audio is enabled and toward 0 otherwise.
class LicenseGate {
  public:
    /// Ramp length. Long enough to be inaudible as a click, short enough to feel immediate.
    static constexpr double kRampSeconds = 0.015;

    /// Call from prepareToPlay.
    void prepare(double sampleRate) noexcept {
        gain_.reset(sampleRate, kRampSeconds);
        gain_.setCurrentAndTargetValue(gain_.getTargetValue());
    }

    /// Processes one block in place. Real-time safe.
    template <typename Sample>
    void process(juce::AudioBuffer<Sample>& buffer, bool audioEnabled) noexcept {
        gain_.setTargetValue(audioEnabled ? 1.0F : 0.0F);
        if (!gain_.isSmoothing()) {
            // Settled, the gain is its target: silent exactly when audio is off.
            if (!audioEnabled) {
                buffer.clear();
            }
            return;
        }
        // Not SmoothedValue::applyGain(), which takes only the float it ramps in: a host may
        // process in double.
        for (int i = 0; i < buffer.getNumSamples(); ++i) {
            const auto gain = static_cast<Sample>(gain_.getNextValue());
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch) {
                buffer.getWritePointer(ch)[i] *= gain;
            }
        }
    }

  private:
    juce::SmoothedValue<float> gain_{1.0F}; // pending sessions pass audio from the first block
};

} // namespace afterglow::juce_adapter
