#include "PluginProcessor.h"
#include <cmath>

namespace
{
juce::AudioProcessorValueTreeState::ParameterLayout makeParameters()
{
    using Float = juce::AudioParameterFloat;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    p.push_back(std::make_unique<Float>("drive", "Drive", juce::NormalisableRange<float>(1.0f, 10.0f, 0.01f), 5.2f));
    p.push_back(std::make_unique<Float>("low", "Low", juce::NormalisableRange<float>(-6.0f, 6.0f, 0.1f), 0.0f));
    p.push_back(std::make_unique<Float>("presence", "Presence", juce::NormalisableRange<float>(-6.0f, 6.0f, 0.1f), -1.5f));
    p.push_back(std::make_unique<Float>("width", "Width", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 72.0f));
    p.push_back(std::make_unique<Float>("output", "Output", juce::NormalisableRange<float>(-18.0f, 6.0f, 0.1f), -4.0f));
    return { p.begin(), p.end() };
}
inline float dbToGain(float db) { return std::pow(10.0f, db / 20.0f); }
}

void RouteToneAudioProcessor::Biquad::lowPass(double sr, float hz, float q)
{
    const double w=juce::MathConstants<double>::twoPi*hz/sr, c=std::cos(w), a=std::sin(w)/(2.0*q);
    const double a0=1.0+a;
    b0=float((1.0-c)*0.5/a0); b1=float((1.0-c)/a0); b2=b0;
    a1=float(-2.0*c/a0); a2=float((1.0-a)/a0);
}
void RouteToneAudioProcessor::Biquad::highPass(double sr, float hz, float q)
{
    const double w=juce::MathConstants<double>::twoPi*hz/sr, c=std::cos(w), a=std::sin(w)/(2.0*q);
    const double a0=1.0+a;
    b0=float((1.0+c)*0.5/a0); b1=float(-(1.0+c)/a0); b2=b0;
    a1=float(-2.0*c/a0); a2=float((1.0-a)/a0);
}
void RouteToneAudioProcessor::Biquad::lowShelf(double sr, float hz, float gainDb)
{
    const double A=std::pow(10.0, gainDb/40.0), w=juce::MathConstants<double>::twoPi*hz/sr;
    const double c=std::cos(w), s=std::sin(w), alpha=s*0.5*std::sqrt(2.0);
    const double beta=2.0*std::sqrt(A)*alpha, a0=(A+1.0)+(A-1.0)*c+beta;
    b0=float(A*((A+1.0)-(A-1.0)*c+beta)/a0);
    b1=float(2.0*A*((A-1.0)-(A+1.0)*c)/a0);
    b2=float(A*((A+1.0)-(A-1.0)*c-beta)/a0);
    a1=float(-2.0*((A-1.0)+(A+1.0)*c)/a0);
    a2=float(((A+1.0)+(A-1.0)*c-beta)/a0);
}
void RouteToneAudioProcessor::Biquad::peak(double sr, float hz, float q, float gainDb)
{
    const double A=std::pow(10.0, gainDb/40.0), w=juce::MathConstants<double>::twoPi*hz/sr;
    const double c=std::cos(w), alpha=std::sin(w)/(2.0*q), a0=1.0+alpha/A;
    b0=float((1.0+alpha*A)/a0); b1=float((-2.0*c)/a0); b2=float((1.0-alpha*A)/a0);
    a1=float((-2.0*c)/a0); a2=float((1.0-alpha/A)/a0);
}
float RouteToneAudioProcessor::Biquad::process(float x)
{
    const float y=b0*x+z1;
    z1=b1*x-a1*y+z2; z2=b2*x-a2*y;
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
    const auto out=l.getMainOutputChannelSet();
    return (out==juce::AudioChannelSet::mono() || out==juce::AudioChannelSet::stereo())
        && out==l.getMainInputChannelSet();
}
void RouteToneAudioProcessor::prepareToPlay(double sr, int)
{
    currentSampleRate=sr;
    for (int c=0;c<2;++c)
    {
        hp[c].highPass(sr, c == 0 ? 72.0f : 1800.0f, 0.707f);
        low[c].lowShelf(sr, 190.0f, 0.0f);
        mid[c].peak(sr, 1250.0f, 0.85f, 1.2f);
        cab[c].lowPass(sr, 4700.0f, 0.707f);
        hp[c].reset(); low[c].reset(); mid[c].reset(); cab[c].reset();
    }
    const int n=juce::jmax(32, int(sr*0.025));
    delayBuffer.setSize(2,n);
    delayBuffer.clear();
    delayWrite=0;
    delayA=juce::jlimit(1,n-1,int(sr*0.0067));
    delayB=juce::jlimit(1,n-1,int(sr*0.0103));
}
void RouteToneAudioProcessor::releaseResources() { delayBuffer.setSize(0,0); }

void RouteToneAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int channels=buffer.getNumChannels(), samples=buffer.getNumSamples();
    if (channels==0) return;
    const float drive=parameters.getRawParameterValue("drive")->load();
    const float lowDb=parameters.getRawParameterValue("low")->load();
    const float presenceDb=parameters.getRawParameterValue("presence")->load();
    const float width=parameters.getRawParameterValue("width")->load()*0.01f;
    const float output=dbToGain(parameters.getRawParameterValue("output")->load());
    const float pre=1.15f+drive*0.92f;
    const float norm=1.0f/std::tanh(pre*0.72f);
    const float presenceGain=dbToGain(presenceDb);
    low[0].lowShelf(currentSampleRate, 190.0f, lowDb);
    const int delaySize=delayBuffer.getNumSamples();

    for (int i=0;i<samples;++i)
    {
        float inL=buffer.getSample(0,i), inR=channels>1?buffer.getSample(1,i):inL;
        const float mono=0.5f*(inL+inR);
        const float dryA=delayBuffer.getSample(0,(delayWrite-delayA+delaySize)%delaySize);
        const float dryB=delayBuffer.getSample(1,(delayWrite-delayB+delaySize)%delaySize);
        delayBuffer.setSample(0,delayWrite,mono);
        delayBuffer.setSample(1,delayWrite,mono);
        delayWrite=(delayWrite+1)%delaySize;

        float x=hp[0].process(mono);
        x=low[0].process(x);
        // Smooth asymmetric valve-like transfer with restrained low-order saturation.
        const float driven=x*pre;
        float y=(std::tanh(driven + 0.075f*driven*driven) - std::tanh(0.0f))*norm;
        y=mid[0].process(y);
        y=cab[0].process(y);
        // Presence is a post-cab shelf-like blend, kept subtle to avoid brittle fizz.
        const float bright=hp[1].process(y);
        y += (presenceGain-1.0f)*bright*0.65f;
        y*=output;

        const float wetL=y*(1.0f-width*0.22f)+dryA*width*0.22f;
        const float wetR=y*(1.0f-width*0.22f)+dryB*width*0.22f;
        buffer.setSample(0,i,wetL);
        if (channels>1) buffer.setSample(1,i,wetR);
    }
}
juce::AudioProcessorEditor* RouteToneAudioProcessor::createEditor()
{
    return new juce::GenericAudioProcessorEditor(*this);
}
void RouteToneAudioProcessor::getStateInformation(juce::MemoryBlock& dest)
{
    if (auto xml=parameters.copyState().createXml()) copyXmlToBinary(*xml,dest);
}
void RouteToneAudioProcessor::setStateInformation(const void* data, int size)
{
    if (auto xml=getXmlFromBinary(data,size))
        if (xml->hasTagName(parameters.state.getType()))
            parameters.replaceState(juce::ValueTree::fromXml(*xml));
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RouteToneAudioProcessor();
}
