#include "PluginProcessor.h"
#include <BinaryData.h>
#include <cmath>
#include <vector>

namespace
{
juce::AudioProcessorValueTreeState::ParameterLayout makeParameters()
{
    using Float = juce::AudioParameterFloat;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    p.push_back(std::make_unique<Float>("drive", "Gain", juce::NormalisableRange<float>(1.0f, 10.0f, 0.01f), 7.2f));
    p.push_back(std::make_unique<Float>("low", "Bass", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    p.push_back(std::make_unique<Float>("mid", "Middle", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 1.5f));
    p.push_back(std::make_unique<Float>("treble", "Treble", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 2.5f));
    p.push_back(std::make_unique<Float>("presence", "Presence", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 1.5f));
    p.push_back(std::make_unique<juce::AudioParameterChoice>("cabinet", "Cabinet",
        juce::StringArray { "1x12 Open", "2x12 Closed", "4x12 Straight", "4x12 Slant" }, 2));
    p.push_back(std::make_unique<Float>("output", "Master", juce::NormalisableRange<float>(-24.0f, 6.0f, 0.1f), -7.0f));
    return { p.begin(), p.end() };
}
inline float dbToGain(float db) { return std::pow(10.0f, db / 20.0f); }

// A deliberately asymmetric triode transfer curve. The bias term models the
// unequal positive/negative swing of a common-cathode valve stage.
inline float triode(float x, float bias, float curvature)
{
    const float v = x + bias;
    return (std::tanh(curvature * v) - std::tanh(curvature * bias)) * (x < 0.0f ? 0.91f : 1.0f);
}
}

void RouteToneAudioProcessor::Biquad::lowPass(double sr, float hz, float q)
{
    const double w = juce::MathConstants<double>::twoPi * hz / sr;
    const double c = std::cos(w), a = std::sin(w) / (2.0 * q), a0 = 1.0 + a;
    b0 = float((1.0 - c) * 0.5 / a0); b1 = float((1.0 - c) / a0); b2 = b0;
    a1 = float(-2.0 * c / a0); a2 = float((1.0 - a) / a0);
}
void RouteToneAudioProcessor::Biquad::highPass(double sr, float hz, float q)
{
    const double w = juce::MathConstants<double>::twoPi * hz / sr;
    const double c = std::cos(w), a = std::sin(w) / (2.0 * q), a0 = 1.0 + a;
    b0 = float((1.0 + c) * 0.5 / a0); b1 = float(-(1.0 + c) / a0); b2 = b0;
    a1 = float(-2.0 * c / a0); a2 = float((1.0 - a) / a0);
}
void RouteToneAudioProcessor::Biquad::lowShelf(double sr, float hz, float gainDb)
{
    const double A = std::pow(10.0, gainDb / 40.0), w = juce::MathConstants<double>::twoPi * hz / sr;
    const double c = std::cos(w), s = std::sin(w), alpha = s * 0.5 * std::sqrt(2.0);
    const double beta = 2.0 * std::sqrt(A) * alpha, a0 = (A + 1.0) + (A - 1.0) * c + beta;
    b0 = float(A * ((A + 1.0) - (A - 1.0) * c + beta) / a0);
    b1 = float(2.0 * A * ((A - 1.0) - (A + 1.0) * c) / a0);
    b2 = float(A * ((A + 1.0) - (A - 1.0) * c - beta) / a0);
    a1 = float(-2.0 * ((A - 1.0) + (A + 1.0) * c) / a0);
    a2 = float(((A + 1.0) + (A - 1.0) * c - beta) / a0);
}
void RouteToneAudioProcessor::Biquad::peak(double sr, float hz, float q, float gainDb)
{
    const double A = std::pow(10.0, gainDb / 40.0), w = juce::MathConstants<double>::twoPi * hz / sr;
    const double c = std::cos(w), alpha = std::sin(w) / (2.0 * q), a0 = 1.0 + alpha / A;
    b0 = float((1.0 + alpha * A) / a0); b1 = float((-2.0 * c) / a0);
    b2 = float((1.0 - alpha * A) / a0); a1 = float((-2.0 * c) / a0);
    a2 = float((1.0 - alpha / A) / a0);
}
void RouteToneAudioProcessor::Biquad::highShelf(double sr, float hz, float gainDb)
{
    const double A = std::pow(10.0, gainDb / 40.0), w = juce::MathConstants<double>::twoPi * hz / sr;
    const double c = std::cos(w), s = std::sin(w), alpha = s * 0.5 * std::sqrt(2.0);
    const double beta = 2.0 * std::sqrt(A) * alpha, a0 = (A + 1.0) - (A - 1.0) * c + beta;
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

void RouteToneAudioProcessor::loadCabinet(int index)
{
    using Conv = juce::dsp::Convolution;
    switch (juce::jlimit(0, 3, index))
    {
        case 0: cabinet.loadImpulseResponse(BinaryData::cab_1x12_open_wav, BinaryData::cab_1x12_open_wavSize,
                    Conv::Stereo::yes, Conv::Trim::yes, 0, Conv::Normalise::yes); break;
        case 1: cabinet.loadImpulseResponse(BinaryData::cab_2x12_closed_wav, BinaryData::cab_2x12_closed_wavSize,
                    Conv::Stereo::yes, Conv::Trim::yes, 0, Conv::Normalise::yes); break;
        case 2: cabinet.loadImpulseResponse(BinaryData::cab_4x12_straight_wav, BinaryData::cab_4x12_straight_wavSize,
                    Conv::Stereo::yes, Conv::Trim::yes, 0, Conv::Normalise::yes); break;
        default: cabinet.loadImpulseResponse(BinaryData::cab_4x12_slant_wav, BinaryData::cab_4x12_slant_wavSize,
                    Conv::Stereo::yes, Conv::Trim::yes, 0, Conv::Normalise::yes); break;
    }
    activeCabinet = index;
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
        const float hp[3] = { 85.0f, 105.0f, 135.0f };
        const float lp[3] = { 10500.0f, 9000.0f, 7800.0f };
        for (int s = 0; s < 3; ++s)
        {
            stageHP[c][s].highPass(osRate, hp[s], 0.707f);
            stageLP[c][s].lowPass(osRate, lp[s], 0.707f);
            stageHP[c][s].reset(); stageLP[c][s].reset();
        }
        bass[c].lowShelf(osRate, 115.0f, 0.0f);
        mid[c].peak(osRate, 780.0f, 0.85f, 0.0f);
        treble[c].highShelf(osRate, 3200.0f, 0.0f);
        presence[c].peak(osRate, 4200.0f, 1.0f, 0.0f);
        powerLow[c].highPass(osRate, 55.0f, 0.707f);
        powerHigh[c].lowPass(osRate, 10500.0f, 0.707f);
        inputHP[c].reset(); bass[c].reset(); mid[c].reset(); treble[c].reset();
        presence[c].reset(); powerLow[c].reset(); powerHigh[c].reset();
        sagEnvelope[c] = 0.0f;
    }

    driveSmooth.reset(osRate, 0.025); outputSmooth.reset(osRate, 0.025);
    bassSmooth.reset(sr, 0.035); midSmooth.reset(sr, 0.035);
    trebleSmooth.reset(sr, 0.035); presenceSmooth.reset(sr, 0.035);
    driveSmooth.setCurrentAndTargetValue(parameters.getRawParameterValue("drive")->load());
    outputSmooth.setCurrentAndTargetValue(dbToGain(parameters.getRawParameterValue("output")->load()));
    bassSmooth.setCurrentAndTargetValue(parameters.getRawParameterValue("low")->load());
    midSmooth.setCurrentAndTargetValue(parameters.getRawParameterValue("mid")->load());
    trebleSmooth.setCurrentAndTargetValue(parameters.getRawParameterValue("treble")->load());
    presenceSmooth.setCurrentAndTargetValue(parameters.getRawParameterValue("presence")->load());

    juce::dsp::ProcessSpec spec { sr, static_cast<juce::uint32>(juce::jmax(1, samplesPerBlock)), 2 };
    cabinet.reset();
    cabinet.prepare(spec);
    loadCabinet(static_cast<int>(parameters.getRawParameterValue("cabinet")->load()));
}

void RouteToneAudioProcessor::releaseResources()
{
    oversampling.reset();
    cabinet.reset();
}

void RouteToneAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int channels = juce::jmin(2, buffer.getNumChannels());
    if (channels == 0) return;

    const int requestedCab = static_cast<int>(parameters.getRawParameterValue("cabinet")->load());
    if (requestedCab != activeCabinet) loadCabinet(requestedCab);

    driveSmooth.setTargetValue(parameters.getRawParameterValue("drive")->load());
    outputSmooth.setTargetValue(dbToGain(parameters.getRawParameterValue("output")->load()));
    bassSmooth.setTargetValue(parameters.getRawParameterValue("low")->load());
    midSmooth.setTargetValue(parameters.getRawParameterValue("mid")->load());
    trebleSmooth.setTargetValue(parameters.getRawParameterValue("treble")->load());
    presenceSmooth.setTargetValue(parameters.getRawParameterValue("presence")->load());

    const double osRate = currentSampleRate * 4.0;
    const int baseSamples = buffer.getNumSamples();
    const float bassDb = bassSmooth.skip(baseSamples), midDb = midSmooth.skip(baseSamples);
    const float trebleDb = trebleSmooth.skip(baseSamples), presenceDb = presenceSmooth.skip(baseSamples);
    for (int c = 0; c < channels; ++c)
    {
        bass[c].lowShelf(osRate, 115.0f, bassDb);
        mid[c].peak(osRate, 780.0f, 0.85f, midDb);
        treble[c].highShelf(osRate, 3200.0f, trebleDb);
        presence[c].peak(osRate, 4200.0f, 1.0f, presenceDb);
    }

    auto block = juce::dsp::AudioBlock<float>(buffer);
    auto osBlock = oversampling.processSamplesUp(block);
    const size_t osSamples = osBlock.getNumSamples();
    const float attack = std::exp(-1.0f / (0.003f * float(osRate)));
    const float release = std::exp(-1.0f / (0.115f * float(osRate)));
    for (size_t i = 0; i < osSamples; ++i)
    {
        const float gain = std::pow(10.0f, (driveSmooth.getNextValue() - 1.0f) * 0.16f);
        const float master = outputSmooth.getNextValue();
        for (int c = 0; c < channels; ++c)
        {
            float* data = osBlock.getChannelPointer(static_cast<size_t>(c));
            float x = inputHP[c].process(data[i]);

            // Three cascaded preamp valve stages with inter-stage filtering.
            x = stageHP[c][0].process(x * gain);
            x = triode(x * 2.65f, 0.12f, 1.55f);
            x = stageLP[c][0].process(x);
            x = stageHP[c][1].process(x * 2.35f);
            x = triode(x, 0.085f, 1.75f);
            x = stageLP[c][1].process(x);
            x = stageHP[c][2].process(x * 1.95f);
            x = triode(x, 0.055f, 1.85f);
            x = stageLP[c][2].process(x);

            // Passive-stack voicing approximation followed by a push-pull
            // power section with supply sag and frequency-dependent feedback.
            x = bass[c].process(x);
            x = mid[c].process(x);
            x = treble[c].process(x);
            x = presence[c].process(x);
            x = powerLow[c].process(x);
            const float powerIn = x * 1.65f;
            float power = triode(powerIn, 0.035f, 1.28f);
            const float level = std::abs(power);
            const float coeff = level > sagEnvelope[c] ? attack : release;
            sagEnvelope[c] = coeff * sagEnvelope[c] + (1.0f - coeff) * level;
            const float sag = 1.0f / (1.0f + 0.28f * sagEnvelope[c]);
            power = powerHigh[c].process(power * sag * 1.18f);
            data[i] = power * master;
        }
    }

    oversampling.processSamplesDown(block);

    // Real cabinet + microphone capture: partitioned convolution with a
    // bundled 4x12 impulse response. Runs after the nonlinear amp stages.
    juce::dsp::AudioBlock<float> cabBlock(buffer);
    juce::dsp::ProcessContextReplacing<float> cabContext(cabBlock);
    cabinet.process(cabContext);
}

juce::AudioProcessorEditor* RouteToneAudioProcessor::createEditor()
{
    return new juce::GenericAudioProcessorEditor(*this);
}
void RouteToneAudioProcessor::getStateInformation(juce::MemoryBlock& dest)
{
    if (auto xml = parameters.copyState().createXml()) copyXmlToBinary(*xml, dest);
}
void RouteToneAudioProcessor::setStateInformation(const void* data, int size)
{
    if (auto xml = getXmlFromBinary(data, size))
        if (xml->hasTagName(parameters.state.getType())) parameters.replaceState(juce::ValueTree::fromXml(*xml));
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new RouteToneAudioProcessor(); }
