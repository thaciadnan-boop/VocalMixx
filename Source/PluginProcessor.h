#pragma once
#include <JuceHeader.h>

class VocalAutoMixProcessor : public juce::AudioProcessor
{
public:
    VocalAutoMixProcessor();
    ~VocalAutoMixProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "VocalAutoMix"; }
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

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;

private:
    using Filter    = juce::dsp::IIR::Filter<float>;
    using Coeffs    = juce::dsp::IIR::Coefficients<float>;
    using Duplicator = juce::dsp::ProcessorDuplicator<Filter, Coeffs>;

    static void setCoeffs (Duplicator& d, Coeffs::Ptr c) { *d.state = *c; }
    void updateEq (float clean, float air, bool rage, bool force);
    void runDeEsser (juce::AudioBuffer<float>& buffer, float amount);
    void runSaturation (juce::AudioBuffer<float>& buffer, float amount);

    Duplicator highPass, mudCut, boxCut, presence, airShelf, deEssHP;
    juce::dsp::Compressor<float> comp1, comp2;
    juce::dsp::Limiter<float> limiter;
    juce::dsp::Gain<float> inGain, outGain;
    juce::AudioBuffer<float> sibBuffer;

    double sampleRateHz = 44100.0;
    float deEssEnv = 0.0f;
    float lastClean = -1.0f, lastAir = -1.0f;
    bool lastRage = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalAutoMixProcessor)
};
