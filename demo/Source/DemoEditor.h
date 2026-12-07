/// @file DemoEditor.h
/// The demo's editor: the licence screens above a gain slider.
#pragma once

#include "DemoProcessor.h"

class DemoEditor final : public juce::AudioProcessorEditor {
  public:
    explicit DemoEditor(DemoProcessor& owner);
    void paint(juce::Graphics& g) override;
    void resized() override;

  private:
    afterglow::juce_adapter::ActivationComponent activation_;
    juce::Slider gain_{juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight};
    juce::SliderParameterAttachment attachment_;
    juce::TextButton window_{"Licence window..."};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DemoEditor)
};
