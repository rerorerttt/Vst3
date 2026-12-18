#include "PluginProcessor.h"
#include <cmath>
#include <vector>

namespace
{
juce::AudioProcessorValueTreeState::ParameterLayout makeParameters()
{
    using Float = juce::AudioParameterFloat;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    p.push_back(std::make_unique<Float>("drive", "Drive", juce::NormalisableRange<float>(1.0f, 10.0f, 0.01f), 4.5f));
    p.push_back(std::make_unique<Float>("low", "Bass", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    p.push_back(std::make_unique<Float>("mid", "Mid", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 2.0f));
    p.push_back(std::make_unique<Float>("treble", "Treble", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 4.0f));
    p.push_back(std::make_unique<Float>("presence", "Presence", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 2.0f));
    p.push_back(std::make_unique<Float>("output", "Output", juce::NormalisableRange<float>(-24.0f, 6.0f, 0.1f), -6.0f));
    return { p.begin(), p.end() };
}

inline float dbToGain(float db) { return std::pow(10.0f, db / 20.0f); }
}

void RouteToneAudioProcessor::Biquad::lowPass(double sr, float hz, float q)
{
    const double w = juce::MathConstants<double>::twoPi * hz / sr;
    const double c = std::cos(w), a = std::sin(w) / (2.0 * q), a0 = 1.0 + a;
    b0 = float((1.0 - c) * 0.5 / a0);
    b1 = float((1.0 - c) / a0);
    b2 = b0;
    a1 = float(-2.0 * c / a0);
    a2 = float((1.0 - a) / a0);
}

void RouteToneAudioProcessor::Biquad::highPass(double sr, float hz, float q)
{
    const double w = juce::MathConstants<double>::twoPi * hz / sr;
    const double c = std::cos(w), a = std::sin(w) / (2.0 * q), a0 = 1.0 + a;
    b0 = float((1.0 + c) * 0.5 / a0);
    b1 = float(-(1.0 + c) / a0);
    b2 = b0;
    a1 = float(-2.0 * c / a0);
    a2 = float((1.0 - a) / a0);
}

void RouteToneAudioProcessor::Biquad::lowShelf(double sr, float hz, float gainDb)
{
    const double A = std::pow(10.0, gainDb / 40.0);
    const double w = juce::MathConstants<double>::twoPi * hz / sr;
    const double c = std::cos(w), s = std::sin(w);
    const double alpha = s * 0.5 * std::sqrt(2.0);
    const double beta = 2.0 * std::sqrt(A) * alpha;
    const double a0 = (A + 1.0) + (A - 1.0) * c + beta;
    b0 = float(A * ((A + 1.0) - (A - 1.0) * c + beta) / a0);
    b1 = float(2.0 * A * ((A - 1.0) - (A + 1.0) * c) / a0);
    b2 = float(A * ((A + 1.0) - (A - 1.0) * c - beta) / a0);
    a1 = float(-2.0 * ((A - 1.0) + (A + 1.0) * c) / a0);
    a2 = float(((A + 1.0) + (A - 1.0) * c - beta) / a0);
}

void RouteToneAudioProcessor::Biquad::peak(double sr, float hz, float q, float gainDb)
{
    const double A = std::pow(10.0, gainDb / 40.0);
    const double w = juce::MathConstants<double>::twoPi * hz / sr;
    const double c = std::cos(w), alpha = std::sin(w) / (2.0 * q), a0 = 1.0 + alpha / A;
    b0 = float((1.0 + alpha * A) / a0);
    b1 = float((-2.0 * c) / a0);
    b2 = float((1.0 - alpha * A) / a0);
    a1 = float((-2.0 * c) / a0);
    a2 = float((1.0 - alpha / A) / a0);
}

void RouteToneAudioProcessor::Biquad::highShelf(double sr, float hz, float gainDb)
{
    const double A = std::pow(10.0, gainDb / 40.0);
    const double w = juce::MathConstants<double>::twoPi * hz / sr;
    const double c = std::cos(w), s = std::sin(w);
    const double alpha = s * 0.5 * std::sqrt(2.0);
    const double beta = 2.0 * std::sqrt(A) * alpha;
    const double a0 = (A + 1.0) - (A - 1.0) * c + beta;
    b0 = float(A * ((A + 1.0) + (A - 1.0) * c + beta) / a0);
    b1 = float(-2.0 * A * ((A - 1.0) + (A + 1.0) * c) / a0);
    b2 = float(A * ((A + 1.0) + (A - 1.0) * c - beta) / a0);
    a1 = float(2.0 * ((A - 1.0) - (A + 1.0) * c) / a0);
    a2 = float(((A + 1.0) - (A - 1.0) * c - beta) / a0);
}

float RouteToneAudioProcessor::Biquad::process(float x)
{
    const float y = b0 * x + z1;
    z1 = b1 * x - a1 * y + z2;
    z2 = b2 * x - a2 * y;
    return y;
}

RouteToneAudioProcessor::RouteToneAudioProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                      .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "PARAMETERS", makeParameters()),
      oversampling(2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true)
{
}

bool RouteToneAudioProcessor::isBusesLayoutSupported(const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo())
        && out == l.getMainInputChannelSet();
}

void RouteToneAudioProcessor::prepareToPlay(double sr, int samplesPerBlock)
{
    currentSampleRate = sr;
    oversampling.reset();
    oversampling.initProcessing(static_cast<size_t>(juce::jmax(1, samplesPerBlock)));
    setLatencySamples(juce::roundToInt(oversampling.getLatencyInSamples()));

    const double osRate = sr * 4.0;
    for (int c = 0; c < 2; ++c)
    {
        inputHP[c].highPass(osRate, 72.0f, 0.707f);
        bass[c].lowShelf(osRate, 120.0f, 0.0f);
        mid[c].peak(osRate, 850.0f, 0.8f, 0.0f);
        treble[c].highShelf(osRate, 3200.0f, 0.0f);
        presence[c].peak(osRate, 4300.0f, 1.1f, 0.0f);
        cabLP[c].lowPass(osRate, 7600.0f, 0.707f);
        inputHP[c].reset(); bass[c].reset(); mid[c].reset();
        treble[c].reset(); presence[c].reset(); cabLP[c].reset();
        sagEnvelope[c] = 0.0f;
    }

    driveSmooth.reset(osRate, 0.025);
    outputSmooth.reset(osRate, 0.025);
    bassSmooth.reset(sr, 0.035);
    midSmooth.reset(sr, 0.035);
    trebleSmooth.reset(sr, 0.035);
    presenceSmooth.reset(sr, 0.035);
    driveSmooth.setCurrentAndTargetValue(parameters.getRawParameterValue("drive")->load());
    outputSmooth.setCurrentAndTargetValue(dbToGain(parameters.getRawParameterValue("output")->load()));
    bassSmooth.setCurrentAndTargetValue(parameters.getRawParameterValue("low")->load());
    midSmooth.setCurrentAndTargetValue(parameters.getRawParameterValue("mid")->load());
    trebleSmooth.setCurrentAndTargetValue(parameters.getRawParameterValue("treble")->load());
    presenceSmooth.setCurrentAndTargetValue(parameters.getRawParameterValue("presence")->load());
}

void RouteToneAudioProcessor::releaseResources()
{
    oversampling.reset();
}

void RouteToneAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int channels = juce::jmin(2, buffer.getNumChannels());
    if (channels == 0)
        return;

    driveSmooth.setTargetValue(parameters.getRawParameterValue("drive")->load());
    outputSmooth.setTargetValue(dbToGain(parameters.getRawParameterValue("output")->load()));
    bassSmooth.setTargetValue(parameters.getRawParameterValue("low")->load());
    midSmooth.setTargetValue(parameters.getRawParameterValue("mid")->load());
    trebleSmooth.setTargetValue(parameters.getRawParameterValue("treble")->load());
    presenceSmooth.setTargetValue(parameters.getRawParameterValue("presence")->load());

    const double osRate = currentSampleRate * 4.0;
    const int baseSamples = buffer.getNumSamples();
    const float bassDb = bassSmooth.skip(baseSamples);
    const float midDb = midSmooth.skip(baseSamples);
    const float trebleDb = trebleSmooth.skip(baseSamples);
    const float presenceDb = presenceSmooth.skip(baseSamples);

    for (int c = 0; c < channels; ++c)
    {
        bass[c].lowShelf(osRate, 120.0f, bassDb);
        mid[c].peak(osRate, 850.0f, 0.8f, midDb);
        treble[c].highShelf(osRate, 3200.0f, trebleDb);
        presence[c].peak(osRate, 4300.0f, 1.1f, presenceDb);
    }

    juce::dsp::AudioBlock<float> block(buffer);
    auto osBlock = oversampling.processSamplesUp(block);
    const size_t osSamples = osBlock.getNumSamples();

    const float attack = std::exp(-1.0f / (0.0025f * float(osRate)));
    const float release = std::exp(-1.0f / (0.085f * float(osRate)));
    for (size_t i = 0; i < osSamples; ++i)
    {
        const float drive = driveSmooth.getNextValue();
        const float output = outputSmooth.getNextValue();
        const float driveGain = std::pow(10.0f, drive * 0.12f);
        for (int c = 0; c < channels; ++c)
        {
            float* data = osBlock.getChannelPointer(static_cast<size_t>(c));
            const float input = inputHP[c].process(data[i]);
            const float driven = input * driveGain;
            const float stage1 = std::tanh(driven);
            const float biased = stage1 * 1.35f + 0.055f;
            const float stage2 = std::tanh(biased) - std::tanh(0.055f);

            const float magnitude = std::abs(stage2);
            const float coefficient = magnitude > sagEnvelope[c] ? attack : release;
            sagEnvelope[c] = coefficient * sagEnvelope[c] + (1.0f - coefficient) * magnitude;
            const float sag = 1.0f / (1.0f + 0.10f * sagEnvelope[c]);

            float y = stage2 * sag;
            y = bass[c].process(y);
            y = mid[c].process(y);
            y = treble[c].process(y);
            y = presence[c].process(y);
            y = cabLP[c].process(y);
            data[i] = y * output;
        }
    }

    oversampling.processSamplesDown(block);
}

juce::AudioProcessorEditor* RouteToneAudioProcessor::createEditor()
{
    return new juce::GenericAudioProcessorEditor(*this);
}

void RouteToneAudioProcessor::getStateInformation(juce::MemoryBlock& dest)
{
    if (auto xml = parameters.copyState().createXml())
        copyXmlToBinary(*xml, dest);
}

void RouteToneAudioProcessor::setStateInformation(const void* data, int size)
{
    if (auto xml = getXmlFromBinary(data, size))
        if (xml->hasTagName(parameters.state.getType()))
            parameters.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RouteToneAudioProcessor();
}
