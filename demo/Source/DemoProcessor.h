/// @file DemoProcessor.h
/// A gain effect gated by the licence: the session latches in prepareToPlay, the gate runs
/// after the processing, on every block.
#pragma once

#include <afterglow_juce/afterglow_juce.h>
#include <juce_audio_processors/juce_audio_processors.h>


class DemoProcessor final : public juce::AudioProcessor {
  public:
    DemoProcessor();

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    using juce::AudioProcessor::processBlock; // the double-precision overload stays JUCE's
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Afterglow Demo"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& dest) override;
    void setStateInformation(const void* data, int size) override;

    afterglow::juce_adapter::LicenseController& license() { return session_.controller(); }
    juce::AudioParameterFloat& gain() { return *gain_; }
    /// Opens the licence screens in a window of their own, as a "Licence..." menu item would.
    /// Message thread.
    void showLicenceWindow();

  private:
    afterglow::juce_adapter::PluginSession session_;
    afterglow::juce_adapter::LicenseGate gate_;
    juce::AudioParameterFloat* gain_;
    // After session_: destroyed first, so the window never outlives the controller, and it
    // closes with the processor instead of staying open after the host closes the plugin.
    std::unique_ptr<afterglow::juce_adapter::ActivationWindow> licenceWindow_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DemoProcessor)
};
