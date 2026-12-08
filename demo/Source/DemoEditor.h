/// @file DemoEditor.h
/// The demo's editor: the licence screens above a gain slider, and whom the licence is for.
#pragma once

#include "DemoProcessor.h"

class DemoEditor final : public juce::AudioProcessorEditor, private juce::ChangeListener {
  public:
    explicit DemoEditor(DemoProcessor& owner);
    ~DemoEditor() override;
    void paint(juce::Graphics& g) override;
    void resized() override;

  private:
    /// Shows whom the licence is for, as the controller's view changes.
    void changeListenerCallback(juce::ChangeBroadcaster*) override;

    afterglow::juce_adapter::LicenseController& license_;
    afterglow::juce_adapter::ActivationComponent activation_;
    juce::Label licensedTo_; ///< "Licensed to Jane Doe (jane@example.com)", or nothing.
    juce::Slider gain_{juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight};
    juce::SliderParameterAttachment attachment_;
    juce::TextButton window_{"Licence window..."};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DemoEditor)
};
