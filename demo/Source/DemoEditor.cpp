// The demo's editor.
#include "DemoEditor.h"

DemoEditor::DemoEditor(DemoProcessor& owner)
    : AudioProcessorEditor(owner), activation_(owner.license()), attachment_(owner.gain(), gain_) {
    // The plugin's look: an accent (buttons derive from it as checkout does), and what the
    // trial includes. A translation would go to activation_.setText().
    afterglow::juce_adapter::Branding branding;
    branding.accent = juce::Colour(0xFF2DD4BF); // teal
    branding.trialIncludes = {"The full plugin for 14 days, with every preset."};
    activation_.setBranding(std::move(branding));
    addAndMakeVisible(activation_);
    addAndMakeVisible(gain_);
    window_.onClick = [&owner] { owner.showLicenceWindow(); };
    addAndMakeVisible(window_);
    setSize(620, 360);
}

void DemoEditor::paint(juce::Graphics& g) {
    g.fillAll(getLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId));
}

void DemoEditor::resized() {
    auto area = getLocalBounds();
    auto bottom = area.removeFromBottom(48).reduced(16, 8);
    window_.setBounds(bottom.removeFromRight(150));
    bottom.removeFromRight(8);
    gain_.setBounds(bottom);
    activation_.setBounds(area);
}
