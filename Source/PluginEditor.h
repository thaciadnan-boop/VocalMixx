#pragma once
#include "PluginProcessor.h"

class VocalAutoMixEditor : public juce::AudioProcessorEditor
{
public:
    explicit VocalAutoMixEditor (VocalAutoMixProcessor&);
    ~VocalAutoMixEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<SliderAtt> att;
    };

    std::array<Knob, 7> knobs;
    juce::ComboBox mode;
    std::unique_ptr<ComboAtt> modeAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalAutoMixEditor)
};
