#pragma once
#include <JuceHeader.h>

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
    double getTailLengthSeconds() const override { return 0.04; }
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
        float b0=1, b1=0, b2=0, a1=0, a2=0, z1=0, z2=0;
        void lowPass(double sr, float hz, float q);
        void highPass(double sr, float hz, float q);
        void lowShelf(double sr, float hz, float gainDb);
        void peak(double sr, float hz, float q, float gainDb);
        float process(float x);
        void reset() { z1=z2=0; }
    };

    Biquad hp[2], low[2], cab[2], mid[2];
    juce::AudioBuffer<float> delayBuffer;
    int delayWrite = 0;
    int delayA = 1, delayB = 1;
    double currentSampleRate = 44100.0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RouteToneAudioProcessor)
};
