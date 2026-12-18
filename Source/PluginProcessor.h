#pragma once
#include <JuceHeader.h>
#include <juce_dsp/juce_dsp.h>
#include <NAM/get_dsp.h>
#include <memory>
#include <vector>

class RouteToneAudioProcessor final : public juce::AudioProcessor
{
public:
    RouteToneAudioProcessor();
    ~RouteToneAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "RouteTone"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.25; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    juce::AudioProcessorValueTreeState parameters;

private:
    struct Biquad
    {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
        float z1 = 0.0f, z2 = 0.0f;
        void lowShelf(double sr, float hz, float gainDb);
        void peak(double sr, float hz, float q, float gainDb);
        void highShelf(double sr, float hz, float gainDb);
        float process(float x);
        void reset() { z1 = z2 = 0.0f; }
    };

    void loadCabinet(int index);

    // Independent mono instances keep the neural model state isolated per channel.
    std::unique_ptr<nam::DSP> ampModel[2];
    std::vector<NAM_SAMPLE> modelInput[2], modelOutput[2];
    int modelBlockCapacity = 0;
    bool modelReady = false;

    Biquad bass[2], mid[2], treble[2], presence[2];
    juce::dsp::Convolution cabinet;
    juce::SmoothedValue<float> driveSmooth, outputSmooth;
    juce::SmoothedValue<float> bassSmooth, midSmooth, trebleSmooth, presenceSmooth;
    int activeCabinet = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RouteToneAudioProcessor)
};
