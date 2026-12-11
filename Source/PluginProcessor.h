#pragma once
#include <JuceHeader.h>
#include "LoudnessMeter.h"

class ReviMeterAudioProcessor final : public juce::AudioProcessor
{
public:
    ReviMeterAudioProcessor();
    ~ReviMeterAudioProcessor() override;
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getValueTreeState() { return apvts; }

    // Measurement state machine (SPEC section 4).
    enum class MeasureState { idle = 0, measuring = 1, paused = 2, done = 3 };
    void learn();            // clear and start a fresh measurement pass
    void togglePause();      // pause / resume an armed measurement
    void resetMeasurement(); // clear everything, back to Idle
    MeasureState getMeasureState() const;
    bool isArmed() const { return armed; }
    bool isUserPaused() const { return userPaused; }

    // Fresh snapshot: recomputes derived statistics from stored data.
    // Call from the message thread (or a test thread), not the audio thread.
    revimeter::Snapshot getMeasurementSnapshot();

    static constexpr const char* targetParameterID = "target";
    static constexpr const char* followParameterID = "follow";

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float>* targetParameter = nullptr;
    std::atomic<float>* followParameter = nullptr;
    revimeter::LoudnessMeter meter;
    double currentSampleRate = 48000.0;
    bool armed = false;          // a Learn pass is in progress (may be paused)
    bool userPaused = false;
    bool wasAccumulating = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReviMeterAudioProcessor)
};
