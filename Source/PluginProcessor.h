#pragma once
#include <JuceHeader.h>
#include <juce_dsp/juce_dsp.h>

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
        void lowPass(double sr, float hz, float q);
        void highPass(double sr, float hz, float q);
        void lowShelf(double sr, float hz, float gainDb);
        void peak(double sr, float hz, float q, float gainDb);
        void highShelf(double sr, float hz, float gainDb);
        float process(float x);
        void reset() { z1 = z2 = 0.0f; }
    };

    void loadCabinet(int index);

    Biquad inputHP[2], stageHP[2][3], stageLP[2][3];
    Biquad bass[2], mid[2], treble[2], presence[2], powerLow[2], powerHigh[2];
    juce::dsp::Oversampling<float> oversampling;
    juce::dsp::Convolution cabinet;
    juce::SmoothedValue<float> driveSmooth, outputSmooth;
    juce::SmoothedValue<float> bassSmooth, midSmooth, trebleSmooth, presenceSmooth;
    float sagEnvelope[2] = { 0.0f, 0.0f };
    int activeCabinet = -1;
    double currentSampleRate = 44100.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RouteToneAudioProcessor)
};
