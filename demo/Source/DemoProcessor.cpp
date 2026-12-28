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
        // No title given: the plugin's name and "licence", in the customer's language.
        licenceWindow_ = std::make_unique<afterglow::juce_adapter::ActivationWindow>(license());
        // A plugin with a look of its own: its full colour scheme, each colour as given, on the
        // screens and the window around them. Any left out would come from the theme.
        afterglow::juce_adapter::Branding branding;
        auto& c = branding.colours;
        c.background = juce::Colour(0xFF14121A);
        c.surface = juce::Colour(0xFF2A2633);
        c.field = juce::Colour(0xFF1D1A24);
        c.text = juce::Colour(0xFFF2EDE4);
        c.mutedText = juce::Colour(0xFFA49C90);
        c.accent = juce::Colour(0xFFFFB454);
        c.accentText = juce::Colour(0xFF14121A);
        c.border = juce::Colour(0xFF4A4452);
        c.error = juce::Colour(0xFFFF6B5E);
        c.warning = juce::Colour(0xFFFFD166);
        c.link = juce::Colour(0xFFFFB454);
        branding.trialIncludes = {"The full plugin for 14 days, with every preset."};
        licenceWindow_->setBranding(std::move(branding));
        // Larger than the default; the customer can resize it within the SDK's limits.
        licenceWindow_->setScreenSize(560, 440);
    }
    licenceWindow_->open();
}
