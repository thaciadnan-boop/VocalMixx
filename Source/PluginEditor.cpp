#include "PluginEditor.h"

VocalAutoMixEditor::VocalAutoMixEditor (VocalAutoMixProcessor& p)
    : AudioProcessorEditor (&p)
{
    static const char* ids[]   = { "in", "clean", "comp", "deess", "sat", "air", "out" };
    static const char* names[] = { "Input", "Clean", "Comp", "De-Ess", "Saturation", "Air", "Output" };

    for (size_t i = 0; i < knobs.size(); ++i)
    {
        auto& k = knobs[i];
        k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
        addAndMakeVisible (k.slider);

        k.label.setText (names[i], juce::dontSendNotification);
        k.label.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (k.label);

        k.att = std::make_unique<SliderAtt> (p.apvts, ids[i], k.slider);
    }

    mode.addItemList ({ "Clean", "Rage" }, 1);
    addAndMakeVisible (mode);
    modeAtt = std::make_unique<ComboAtt> (p.apvts, "mode", mode);

    setSize (700, 270);
}

void VocalAutoMixEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff14141a));
    g.setColour (juce::Colours::white);
    g.setFont (24.0f);
    g.drawText ("VOCAL AUTOMIX", 20, 12, 300, 30, juce::Justification::left);
    g.setColour (juce::Colours::grey);
    g.setFont (13.0f);
    g.drawText ("EQ - Compressor - De-Esser - Saturation - Air - Limiter  |  kein Autotune, Reverb, Delay",
                20, 40, 520, 20, juce::Justification::left);
}

void VocalAutoMixEditor::resized()
{
    auto area = getLocalBounds();
    mode.setBounds (getWidth() - 140, 16, 120, 28);

    area.removeFromTop (75);
    area.reduceHorizontally (10);
    const int w = area.getWidth() / (int) knobs.size();

    for (auto& k : knobs)
    {
        auto cell = area.removeFromLeft (w);
        k.label.setBounds (cell.removeFromTop (22));
        k.slider.setBounds (cell.reduced (4));
    }
}
