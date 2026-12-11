#include "PluginEditor.h"

namespace
{
juce::String fmtLUFS (double v, int decimals = 1)
{
    if (! std::isfinite (v)) return "--";
    return juce::String (v, decimals);
}
juce::String fmtTime (double seconds)
{
    const int total = (int) std::floor (seconds);
    return juce::String (total / 60) + ":" + juce::String (total % 60).paddedLeft ('0', 2);
}
void styleLabel (juce::Label& l, float fontSize, bool bold = false)
{
    l.setFont (juce::FontOptions (fontSize, bold ? juce::Font::bold : juce::Font::plain));
    l.setColour (juce::Label::textColourId, juce::Colours::white);
}
} // namespace

ReviMeterAudioProcessorEditor::ReviMeterAudioProcessorEditor (ReviMeterAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setSize (520, 360);

    styleLabel (titleLabel, 20.0f, true);
    titleLabel.setText ("ReviMeter", juce::dontSendNotification);
    addAndMakeVisible (titleLabel);

    followToggle.setColour (juce::ToggleButton::textColourId, juce::Colours::white);
    addAndMakeVisible (followToggle);
    followAttachment = std::make_unique<ButtonAttachment> (
        audioProcessor.getValueTreeState(), ReviMeterAudioProcessor::followParameterID, followToggle);

    styleLabel (targetLabel, 13.0f);
    targetLabel.setText ("Target", juce::dontSendNotification);
    addAndMakeVisible (targetLabel);
    targetSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    targetSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 20);
    addAndMakeVisible (targetSlider);
    targetAttachment = std::make_unique<SliderAttachment> (
        audioProcessor.getValueTreeState(), ReviMeterAudioProcessor::targetParameterID, targetSlider);
    styleLabel (targetUnitLabel, 13.0f);
    targetUnitLabel.setText ("LUFS", juce::dontSendNotification);
    addAndMakeVisible (targetUnitLabel);
    styleLabel (deltaLabel, 13.0f);
    deltaLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (deltaLabel);

    styleLabel (integratedLabel, 15.0f);
    integratedLabel.setText ("Integrated", juce::dontSendNotification);
    addAndMakeVisible (integratedLabel);
    styleLabel (integratedValue, 32.0f, true);
    addAndMakeVisible (integratedValue);
    styleLabel (integratedUnitLabel, 13.0f);
    integratedUnitLabel.setText ("LUFS", juce::dontSendNotification);
    addAndMakeVisible (integratedUnitLabel);

    styleLabel (shortTermLabel, 13.0f);
    shortTermLabel.setText ("Short-term", juce::dontSendNotification);
    addAndMakeVisible (shortTermLabel);
    styleLabel (shortTermValue, 20.0f, true);
    addAndMakeVisible (shortTermValue);
    styleLabel (momentaryLabel, 13.0f);
    momentaryLabel.setText ("Momentary", juce::dontSendNotification);
    addAndMakeVisible (momentaryLabel);
    styleLabel (momentaryValue, 20.0f, true);
    addAndMakeVisible (momentaryValue);

    learnButton.onClick = [this] { audioProcessor.learn(); };
    pauseButton.onClick = [this] { audioProcessor.togglePause(); };
    resetButton.onClick = [this] { audioProcessor.resetMeasurement(); };
    addAndMakeVisible (learnButton);
    addAndMakeVisible (pauseButton);
    addAndMakeVisible (resetButton);

    styleLabel (truePeakLabel, 15.0f);
    truePeakLabel.setText ("True Peak", juce::dontSendNotification);
    addAndMakeVisible (truePeakLabel);
    styleLabel (truePeakValue, 26.0f, true);
    addAndMakeVisible (truePeakValue);
    styleLabel (truePeakUnitLabel, 13.0f);
    truePeakUnitLabel.setText ("dBTP", juce::dontSendNotification);
    addAndMakeVisible (truePeakUnitLabel);
    overLabel.setText ("OVER", juce::dontSendNotification);
    overLabel.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    overLabel.setJustificationType (juce::Justification::centred);
    overLabel.setColour (juce::Label::backgroundColourId, juce::Colour (0xff333333));
    overLabel.setColour (juce::Label::textColourId, juce::Colours::grey);
    addAndMakeVisible (overLabel);

    styleLabel (samplePeakLabel, 13.0f);
    samplePeakLabel.setText ("Sample Peak", juce::dontSendNotification);
    addAndMakeVisible (samplePeakLabel);
    styleLabel (samplePeakValue, 13.0f);
    addAndMakeVisible (samplePeakValue);

    styleLabel (lraLabel, 13.0f);
    lraLabel.setText ("LRA", juce::dontSendNotification);
    addAndMakeVisible (lraLabel);
    styleLabel (lraValue, 13.0f);
    addAndMakeVisible (lraValue);
    styleLabel (plrLabel, 13.0f);
    plrLabel.setText ("PLR", juce::dontSendNotification);
    addAndMakeVisible (plrLabel);
    styleLabel (plrValue, 13.0f);
    addAndMakeVisible (plrValue);
    styleLabel (stateValue, 13.0f);
    stateValue.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (stateValue);

    styleLabel (percentilesLabel, 13.0f);
    percentilesLabel.setText ("ST Percentiles", juce::dontSendNotification);
    addAndMakeVisible (percentilesLabel);
    styleLabel (percentilesValue, 13.0f);
    addAndMakeVisible (percentilesValue);

    stBar.setPercentageDisplay (false);
    addAndMakeVisible (stBar);

    noteLabel.setText ("Per-track measurement - not a master-bus loudness figure.", juce::dontSendNotification);
    noteLabel.setFont (juce::FontOptions (11.0f));
    noteLabel.setColour (juce::Label::textColourId, juce::Colours::grey);
    addAndMakeVisible (noteLabel);

    versionLabel.setText ("v" + juce::String (ProjectInfo::versionString), juce::dontSendNotification);
    versionLabel.setFont (juce::FontOptions (11.0f));
    versionLabel.setJustificationType (juce::Justification::bottomRight);
    versionLabel.setColour (juce::Label::textColourId, juce::Colours::grey);
    addAndMakeVisible (versionLabel);

    startTimerHz (10);
}

ReviMeterAudioProcessorEditor::~ReviMeterAudioProcessorEditor() = default;

void ReviMeterAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1e1e24));
}

void ReviMeterAudioProcessorEditor::resized()
{
    titleLabel.setBounds (16, 10, 200, 28);
    followToggle.setBounds (316, 12, 188, 24);
    targetLabel.setBounds (16, 44, 56, 24);
    targetSlider.setBounds (76, 44, 150, 24);
    targetUnitLabel.setBounds (230, 44, 44, 24);
    deltaLabel.setBounds (282, 44, 222, 24);
    integratedLabel.setBounds (16, 80, 120, 32);
    integratedValue.setBounds (140, 72, 190, 44);
    integratedUnitLabel.setBounds (334, 84, 50, 24);
    shortTermLabel.setBounds (16, 122, 120, 24);
    shortTermValue.setBounds (140, 118, 190, 28);
    momentaryLabel.setBounds (16, 150, 120, 24);
    momentaryValue.setBounds (140, 148, 190, 28);
    learnButton.setBounds (396, 72, 108, 30);
    pauseButton.setBounds (396, 106, 108, 30);
    resetButton.setBounds (396, 140, 108, 30);
    truePeakLabel.setBounds (16, 190, 120, 24);
    truePeakValue.setBounds (140, 182, 190, 36);
    truePeakUnitLabel.setBounds (334, 190, 50, 24);
    overLabel.setBounds (396, 186, 108, 28);
    samplePeakLabel.setBounds (16, 224, 120, 24);
    samplePeakValue.setBounds (140, 224, 364, 24);
    lraLabel.setBounds (16, 252, 60, 24);
    lraValue.setBounds (76, 252, 96, 24);
    plrLabel.setBounds (186, 252, 44, 24);
    plrValue.setBounds (234, 252, 96, 24);
    stateValue.setBounds (344, 252, 160, 24);
    percentilesLabel.setBounds (16, 280, 120, 24);
    percentilesValue.setBounds (140, 280, 364, 24);
    stBar.setBounds (16, 308, 488, 10);
    noteLabel.setBounds (16, 326, 410, 16);
    versionLabel.setBounds (434, 326, 70, 16);
}

void ReviMeterAudioProcessorEditor::timerCallback()
{
    const auto snap = audioProcessor.getMeasurementSnapshot();
    const float target = audioProcessor.getValueTreeState()
                             .getRawParameterValue (ReviMeterAudioProcessor::targetParameterID)->load();

    integratedValue.setText (fmtLUFS (snap.integratedLUFS), juce::dontSendNotification);
    shortTermValue.setText (fmtLUFS (snap.shortTermLUFS), juce::dontSendNotification);
    momentaryValue.setText (fmtLUFS (snap.momentaryLUFS), juce::dontSendNotification);

    const double tpDb = snap.truePeak > 0.0 ? 20.0 * std::log10 (snap.truePeak)
                                            : -std::numeric_limits<double>::infinity();
    truePeakValue.setText (snap.numBlocks > 0 || snap.truePeak > 0.0 ? fmtLUFS (tpDb) : "--",
                           juce::dontSendNotification);

    auto fmtPeak = [] (double lin) {
        return lin > 0.0 ? juce::String (20.0 * std::log10 (lin), 1) : juce::String ("--");
    };
    samplePeakValue.setText ("L " + fmtPeak (snap.samplePeakL)
                                 + (snap.hasRightChannel ? "    R " + fmtPeak (snap.samplePeakR) : "")
                                 + "  dBFS",
                             juce::dontSendNotification);

    lraValue.setText (snap.hasLRA ? juce::String (snap.lraLU, 1) + " LU" : "--", juce::dontSendNotification);
    plrValue.setText (snap.hasIntegrated && std::isfinite (tpDb)
                          ? juce::String (tpDb - snap.integratedLUFS, 1) + " dB"
                          : "--",
                      juce::dontSendNotification);
    percentilesValue.setText (snap.hasPercentiles
                                  ? "P10 " + fmtLUFS (snap.p10) + "   P50 " + fmtLUFS (snap.p50)
                                        + "   P90 " + fmtLUFS (snap.p90) + "   P95 " + fmtLUFS (snap.p95)
                                  : "--",
                              juce::dontSendNotification);

    deltaLabel.setText (snap.hasIntegrated
                            ? "Delta to target:  " + juce::String (snap.integratedLUFS - (double) target, 1) + " LU"
                            : "Delta to target:  --",
                        juce::dontSendNotification);

    juce::String stateText;
    switch (audioProcessor.getMeasureState())
    {
        case ReviMeterAudioProcessor::MeasureState::idle: stateText = "Idle"; break;
        case ReviMeterAudioProcessor::MeasureState::measuring: stateText = "Measuring"; break;
        case ReviMeterAudioProcessor::MeasureState::paused: stateText = "Paused"; break;
        case ReviMeterAudioProcessor::MeasureState::done: stateText = "Done"; break;
    }
    stateValue.setText (stateText + "  ·  " + fmtTime (snap.elapsedSeconds), juce::dontSendNotification);
    pauseButton.setButtonText (audioProcessor.isUserPaused() ? "Resume" : "Pause");

    overLabel.setColour (juce::Label::backgroundColourId,
                         snap.over ? juce::Colour (0xffcc2222) : juce::Colour (0xff333333));
    overLabel.setColour (juce::Label::textColourId,
                         snap.over ? juce::Colours::white : juce::Colours::grey);

    stBarLevel = std::isfinite (snap.shortTermLUFS)
                     ? juce::jlimit (0.0, 1.0, (snap.shortTermLUFS + 60.0) / 60.0)
                     : 0.0;
    stBar.repaint();
}
