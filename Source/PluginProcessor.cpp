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
    p.push_back(std::make_unique<Float>("drive", "Input Gain",
        juce::NormalisableRange<float>(-12.0f, 18.0f, 0.1f), 0.0f));
    p.push_back(std::make_unique<Float>("low", "Bass",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    p.push_back(std::make_unique<Float>("mid", "Middle",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    p.push_back(std::make_unique<Float>("treble", "Treble",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    p.push_back(std::make_unique<Float>("presence", "Presence",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    p.push_back(std::make_unique<juce::AudioParameterChoice>("cabinet", "Cabinet",
        juce::StringArray { "1x12 Open", "2x12 Closed", "4x12 Straight", "4x12 Slant" }, 2));
    p.push_back(std::make_unique<Float>("output", "Master",
        juce::NormalisableRange<float>(-24.0f, 6.0f, 0.1f), -8.0f));
    return { p.begin(), p.end() };
}

inline float dbToGain(float db) { return std::pow(10.0f, db / 20.0f); }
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
      parameters(*this, nullptr, "PARAMETERS", makeParameters())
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
    modelReady = false;
    modelBlockCapacity = juce::jmax(2048, samplesPerBlock);
    for (int c = 0; c < 2; ++c)
    {
        modelInput[c].assign(static_cast<size_t>(modelBlockCapacity), 0.0f);
        modelOutput[c].assign(static_cast<size_t>(modelBlockCapacity), 0.0f);
        ampModel[c].reset();
    }

    try
    {
        const auto* modelBegin = BinaryData::HighGain5150_nam;
        const auto modelJson = nlohmann::json::parse(modelBegin, modelBegin + BinaryData::HighGain5150_namSize);
        for (int c = 0; c < 2; ++c)
        {
            ampModel[c] = nam::get_dsp(modelJson, nam::DspLoadOptions { false });
            ampModel[c]->Reset(sr, modelBlockCapacity);
        }
        modelReady = ampModel[0] != nullptr && ampModel[1] != nullptr;
    }
    catch (const std::exception&)
    {
        modelReady = false;
    }

    for (int c = 0; c < 2; ++c)
    {
        bass[c].lowShelf(sr, 110.0f, 0.0f);
        mid[c].peak(sr, 750.0f, 0.9f, 0.0f);
        treble[c].highShelf(sr, 3400.0f, 0.0f);
        presence[c].peak(sr, 4300.0f, 1.0f, 0.0f);
        bass[c].reset(); mid[c].reset(); treble[c].reset(); presence[c].reset();
    }

    driveSmooth.reset(sr, 0.025);
    outputSmooth.reset(sr, 0.025);
    bassSmooth.reset(sr, 0.035);
    midSmooth.reset(sr, 0.035);
    trebleSmooth.reset(sr, 0.035);
    presenceSmooth.reset(sr, 0.035);
    driveSmooth.setCurrentAndTargetValue(dbToGain(parameters.getRawParameterValue("drive")->load()));
    outputSmooth.setCurrentAndTargetValue(dbToGain(parameters.getRawParameterValue("output")->load()));
    bassSmooth.setCurrentAndTargetValue(parameters.getRawParameterValue("low")->load());
    midSmooth.setCurrentAndTargetValue(parameters.getRawParameterValue("mid")->load());
    trebleSmooth.setCurrentAndTargetValue(parameters.getRawParameterValue("treble")->load());
    presenceSmooth.setCurrentAndTargetValue(parameters.getRawParameterValue("presence")->load());

    juce::dsp::ProcessSpec spec { sr, static_cast<juce::uint32>(modelBlockCapacity), 2 };
    cabinet.reset();
    cabinet.prepare(spec);
    loadCabinet(static_cast<int>(parameters.getRawParameterValue("cabinet")->load()));
}

void RouteToneAudioProcessor::releaseResources()
{
    cabinet.reset();
    for (auto& model : ampModel)
        model.reset();
    modelReady = false;
}

void RouteToneAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int channels = juce::jmin(2, buffer.getNumChannels());
    const int totalSamples = buffer.getNumSamples();
    const double sr = getSampleRate();
    if (channels == 0 || !modelReady)
        return;

    const int requestedCab = static_cast<int>(parameters.getRawParameterValue("cabinet")->load());
    if (requestedCab != activeCabinet)
        loadCabinet(requestedCab);

    driveSmooth.setTargetValue(dbToGain(parameters.getRawParameterValue("drive")->load()));
    outputSmooth.setTargetValue(dbToGain(parameters.getRawParameterValue("output")->load()));
    bassSmooth.setTargetValue(parameters.getRawParameterValue("low")->load());
    midSmooth.setTargetValue(parameters.getRawParameterValue("mid")->load());
    trebleSmooth.setTargetValue(parameters.getRawParameterValue("treble")->load());
    presenceSmooth.setTargetValue(parameters.getRawParameterValue("presence")->load());

    for (int offset = 0; offset < totalSamples; )
    {
        const int count = juce::jmin(modelBlockCapacity, totalSamples - offset);

        // Prepare the input for the trained amplifier model without allocating on the audio thread.
        for (int i = 0; i < count; ++i)
        {
            const float inputGain = driveSmooth.getNextValue();
            for (int c = 0; c < channels; ++c)
                modelInput[c][static_cast<size_t>(i)] = buffer.getReadPointer(c)[offset + i] * inputGain;
        }

        for (int c = 0; c < channels; ++c)
        {
            NAM_SAMPLE* inChannels[] = { modelInput[c].data() };
            NAM_SAMPLE* outChannels[] = { modelOutput[c].data() };
            ampModel[c]->process(inChannels, outChannels, count);
            auto* destination = buffer.getWritePointer(c) + offset;
            for (int i = 0; i < count; ++i)
                destination[i] = modelOutput[c][static_cast<size_t>(i)];
        }

        const float bassDb = bassSmooth.skip(count);
        const float midDb = midSmooth.skip(count);
        const float trebleDb = trebleSmooth.skip(count);
        const float presenceDb = presenceSmooth.skip(count);
        for (int c = 0; c < channels; ++c)
        {
            bass[c].lowShelf(sr, 110.0f, bassDb);
            mid[c].peak(sr, 750.0f, 0.9f, midDb);
            treble[c].highShelf(sr, 3400.0f, trebleDb);
            presence[c].peak(sr, 4300.0f, 1.0f, presenceDb);
        }

        for (int i = 0; i < count; ++i)
        {
            const float master = outputSmooth.getNextValue();
            for (int c = 0; c < channels; ++c)
            {
                auto* destination = buffer.getWritePointer(c) + offset;
                float sample = destination[i];
                sample = bass[c].process(sample);
                sample = mid[c].process(sample);
                sample = treble[c].process(sample);
                sample = presence[c].process(sample);
                destination[i] = sample * master;
            }
        }

        offset += count;
    }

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
