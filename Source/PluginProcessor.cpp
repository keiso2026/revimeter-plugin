#include "PluginProcessor.h"
#include "PluginEditor.h"

ReviMeterAudioProcessor::ReviMeterAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
    targetParameter = apvts.getRawParameterValue (targetParameterID);
    followParameter = apvts.getRawParameterValue (followParameterID);
}
ReviMeterAudioProcessor::~ReviMeterAudioProcessor() = default;

juce::AudioProcessorValueTreeState::ParameterLayout ReviMeterAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { targetParameterID, 1 }, "Target",
        juce::NormalisableRange<float> (-30.0f, -6.0f, 0.1f), -14.0f,
        juce::AudioParameterFloatAttributes().withLabel ("LUFS")
            .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " LUFS"; })));
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { followParameterID, 1 }, "Transport Follow", true));
    return layout;
}

void ReviMeterAudioProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = sampleRate;
    meter.prepare (sampleRate, std::clamp (getTotalNumInputChannels(), 1, 2));
    setLatencySamples (0);
    wasAccumulating = false;
}
void ReviMeterAudioProcessor::releaseResources() {}

bool ReviMeterAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& in = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();
    return (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo()) && out == in;
}

void ReviMeterAudioProcessor::learn()
{
    meter.reset();
    armed = true;
    userPaused = false;
    wasAccumulating = false;
}
void ReviMeterAudioProcessor::togglePause()
{
    if (armed) userPaused = ! userPaused;
}
void ReviMeterAudioProcessor::resetMeasurement()
{
    meter.reset();
    armed = false;
    userPaused = false;
    wasAccumulating = false;
}

ReviMeterAudioProcessor::MeasureState ReviMeterAudioProcessor::getMeasureState() const
{
    if (! armed)
        return meter.getNumBlocks() > 0 ? MeasureState::done : MeasureState::idle;
    if (userPaused || ! wasAccumulating)
        return MeasureState::paused;   // paused by the user, or armed and waiting for the transport
    return MeasureState::measuring;
}

revimeter::Snapshot ReviMeterAudioProcessor::getMeasurementSnapshot()
{
    meter.computeDerived();
    return meter.getSnapshot();
}

void ReviMeterAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    // Pass-through analyser: the buffer is never written to.
    const int numIn = getTotalNumInputChannels();
    const int numSamples = buffer.getNumSamples();
    if (numIn < 1 || numSamples < 1) return;

    bool playing = true;   // no play head (standalone / tests): treat as playing
    if (auto* playHead = getPlayHead())
        if (auto position = playHead->getPosition())
            playing = position->getIsPlaying();

    const bool follow = followParameter != nullptr && followParameter->load() > 0.5f;

    // Transport stopped after having accumulated: freeze the pass as Done.
    if (armed && follow && wasAccumulating && ! playing)
    {
        armed = false;
        userPaused = false;
    }

    const bool accumulating = armed && ! userPaused && (! follow || playing);
    wasAccumulating = accumulating;

    const float* channels[2] = { buffer.getReadPointer (0),
                                 numIn > 1 ? buffer.getReadPointer (1) : buffer.getReadPointer (0) };
    const int measured = std::min (numIn, 2);
    meter.process (channels, numSamples, accumulating);
}

juce::AudioProcessorEditor* ReviMeterAudioProcessor::createEditor()
{
    return new ReviMeterAudioProcessorEditor (*this);
}

// State: APVTS parameters + a "Measurement" child holding the learned
// measurement. Doubles that must round-trip exactly are stored as
// int64 bit patterns; block energies (float) and histogram counts are
// stored as text with enough digits for an exact round-trip.
namespace
{
juce::var doubleToVar (double d)
{
    int64_t bits;
    std::memcpy (&bits, &d, sizeof (bits));
    return juce::var ((juce::int64) bits);
}
double varToDouble (const juce::var& v)
{
    const juce::int64 bits = (juce::int64) v;
    double d;
    std::memcpy (&d, &bits, sizeof (d));
    return d;
}
juce::String blocksToString (const revimeter::LoudnessMeter& m)
{
    juce::String s;
    const int n = m.getNumBlocks();
    const auto& blocks = m.getBlocks();
    for (int i = 0; i < n; ++i)
    {
        if (i > 0) s += ' ';
        char buf[32];
        std::snprintf (buf, sizeof (buf), "%.9g", (double) blocks[(size_t) i]);
        s += buf;
    }
    return s;
}
juce::String histogramToString (const revimeter::LoudnessMeter& m)
{
    juce::String s;
    for (int i = 0; i < revimeter::kHistogramBins; ++i)
    {
        if (i > 0) s += ' ';
        s += juce::String (m.getHistogramBin (i));
    }
    return s;
}
std::vector<float> stringToBlocks (const juce::String& s)
{
    std::vector<float> out;
    for (auto& tok : juce::StringArray::fromTokens (s, " ", ""))
        out.push_back ((float) tok.getDoubleValue());
    return out;
}
std::vector<uint32_t> stringToHistogram (const juce::String& s)
{
    std::vector<uint32_t> out;
    for (auto& tok : juce::StringArray::fromTokens (s, " ", ""))
        out.push_back ((uint32_t) tok.getIntValue());
    out.resize ((size_t) revimeter::kHistogramBins, 0);
    return out;
}
} // namespace

void ReviMeterAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    if (! state.isValid()) return;
    meter.computeDerived();
    juce::ValueTree meas ("Measurement");
    meas.setProperty ("version", 1, nullptr);
    meas.setProperty ("armed", armed, nullptr);
    meas.setProperty ("userPaused", userPaused, nullptr);
    meas.setProperty ("numChannels", meter.getNumChannels(), nullptr);
    meas.setProperty ("samplePeakL", doubleToVar (meter.getSamplePeak (0)), nullptr);
    meas.setProperty ("samplePeakR", doubleToVar (meter.getSamplePeak (1)), nullptr);
    meas.setProperty ("truePeakL", doubleToVar (meter.getTruePeak (0)), nullptr);
    meas.setProperty ("truePeakR", doubleToVar (meter.getTruePeak (1)), nullptr);
    meas.setProperty ("elapsedSamples", (juce::int64) meter.getElapsedSamples(), nullptr);
    meas.setProperty ("activeSamples", (juce::int64) meter.getActiveSamples(), nullptr);
    meas.setProperty ("blocks", blocksToString (meter), nullptr);
    meas.setProperty ("histogram", histogramToString (meter), nullptr);
    state.addChild (meas, -1, nullptr);
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void ReviMeterAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    auto tree = juce::ValueTree::fromXml (*xml);
    auto meas = tree.getChildWithName ("Measurement");
    apvts.replaceState (tree);
    if (meas.isValid())
    {
        auto blocks = stringToBlocks (meas.getProperty ("blocks", "").toString());
        auto hist = stringToHistogram (meas.getProperty ("histogram", "").toString());
        meter.restore (blocks.data(), (int) blocks.size(), hist.data(),
                       varToDouble (meas.getProperty ("samplePeakL", doubleToVar (0.0))),
                       varToDouble (meas.getProperty ("samplePeakR", doubleToVar (0.0))),
                       varToDouble (meas.getProperty ("truePeakL", doubleToVar (0.0))),
                       varToDouble (meas.getProperty ("truePeakR", doubleToVar (0.0))),
                       (long long) (juce::int64) meas.getProperty ("elapsedSamples", 0),
                       (long long) (juce::int64) meas.getProperty ("activeSamples", 0));
        armed = (bool) meas.getProperty ("armed", false);
        userPaused = (bool) meas.getProperty ("userPaused", false);
        wasAccumulating = false;
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ReviMeterAudioProcessor();
}
