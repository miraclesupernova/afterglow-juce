// The demo's audio: gain, then the licence gate.
#include "DemoProcessor.h"

#include "DemoEditor.h"

DemoProcessor::DemoProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)) {
    addParameter(gain_ = new juce::AudioParameterFloat(juce::ParameterID{"gain", 1}, "Gain",
                                                       juce::NormalisableRange<float>(0.0F, 2.0F),
                                                       1.0F));
}

void DemoProcessor::prepareToPlay(double sampleRate, int) {
    session_.prepare(); // starts the licence controller once: never in the constructor
    gate_.prepare(sampleRate);
}

bool DemoProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto out = layouts.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo()) &&
           out == layouts.getMainInputChannelSet();
}

void DemoProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    buffer.applyGain(gain_->get());
    gate_.process(buffer,
                  session_.audioEnabled(
                      afterglow::juce_adapter::PluginSession::transportPlaying(getPlayHead())));
}

juce::AudioProcessorEditor* DemoProcessor::createEditor() {
    return new DemoEditor(*this);
}

void DemoProcessor::getStateInformation(juce::MemoryBlock& dest) {
    juce::MemoryOutputStream(dest, false).writeFloat(gain_->get());
}

void DemoProcessor::setStateInformation(const void* data, int size) {
    if (size >= 4) {
        *gain_ = juce::MemoryInputStream(data, static_cast<std::size_t>(size), false).readFloat();
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new DemoProcessor();
}

void DemoProcessor::showLicenceWindow() {
    if (licenceWindow_ == nullptr) {
        licenceWindow_ = std::make_unique<afterglow::juce_adapter::ActivationWindow>(
            license(), "Afterglow Demo licence");
    }
    licenceWindow_->open();
}
