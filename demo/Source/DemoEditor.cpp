// The demo's editor.
#include "DemoEditor.h"

DemoEditor::DemoEditor(DemoProcessor& owner)
    : AudioProcessorEditor(owner), activation_(owner.license()), attachment_(owner.gain(), gain_) {
    addAndMakeVisible(activation_);
    addAndMakeVisible(gain_);
    setSize(620, 300);
}

void DemoEditor::paint(juce::Graphics& g) {
    g.fillAll(getLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId));
}

void DemoEditor::resized() {
    auto area = getLocalBounds();
    gain_.setBounds(area.removeFromBottom(48).reduced(16, 8));
    activation_.setBounds(area);
}
