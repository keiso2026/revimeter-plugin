#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

class ReviMeterAudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ReviMeterAudioProcessorEditor (ReviMeterAudioProcessor& processor);
    ~ReviMeterAudioProcessorEditor() override;
    void paint (juce::Graphics& g) override;
    void resized() override;
private:
    void timerCallback() override;
    ReviMeterAudioProcessor& audioProcessor;
    juce::Label titleLabel, targetLabel, targetUnitLabel, deltaLabel;
    juce::Label integratedLabel, integratedValue, integratedUnitLabel;
    juce::Label shortTermLabel, shortTermValue, momentaryLabel, momentaryValue;
    juce::Label truePeakLabel, truePeakValue, truePeakUnitLabel, overLabel;
    juce::Label samplePeakLabel, samplePeakValue;
    juce::Label lraLabel, lraValue, plrLabel, plrValue, stateValue;
    juce::Label percentilesLabel, percentilesValue;
    juce::Label noteLabel, versionLabel;
    juce::Slider targetSlider;
    juce::ToggleButton followToggle { "Follow Transport" };
    juce::TextButton learnButton { "Learn" }, pauseButton { "Pause" }, resetButton { "Reset" };
    double stBarLevel = 0.0;
    juce::ProgressBar stBar { stBarLevel };
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<SliderAttachment> targetAttachment;
    std::unique_ptr<ButtonAttachment> followAttachment;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReviMeterAudioProcessorEditor)
};
