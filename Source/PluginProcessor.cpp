#include "PluginProcessor.h"
#include "PluginEditor.h"

VocalAutoMixProcessor::VocalAutoMixProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout VocalAutoMixProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "mode", 1 }, "Mode", juce::StringArray { "Clean", "Rage" }, 0));

    auto pct = [&layout] (const char* id, const char* name, float def)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name,
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), def,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
    };
    auto db = [&layout] (const char* id, const char* name)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name,
            juce::NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
    };

    db  ("in",    "Input");
    pct ("clean", "Clean",      60.0f);
    pct ("comp",  "Comp",       50.0f);
    pct ("deess", "De-Ess",     50.0f);
    pct ("sat",   "Saturation", 25.0f);
    pct ("air",   "Air",        40.0f);
    db  ("out",   "Output");

    return layout;
}

bool VocalAutoMixProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& in  = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void VocalAutoMixProcessor::updateEq (float clean, float air, bool rage, bool force)
{
    if (! force && clean == lastClean && air == lastAir && rage == lastRage)
        return;

    lastClean = clean; lastAir = air; lastRage = rage;
    const double sr = sampleRateHz;

    // 1) Tiefen weg (Rumpeln, Poppschutz)
    setCoeffs (highPass, Coeffs::makeHighPass (sr, 70.0f + 40.0f * clean));
    // 2) Mulm / Boxigkeit raus
    setCoeffs (mudCut, Coeffs::makePeakFilter (sr, 280.0f, 1.0f,
                  juce::Decibels::decibelsToGain (-(1.0f + 3.0f * clean))));
    setCoeffs (boxCut, Coeffs::makePeakFilter (sr, 550.0f, 1.2f,
                  juce::Decibels::decibelsToGain (-(0.5f + 1.5f * clean))));
    // 3) Praesenz + Air
    const float presDb = air * (rage ? 3.0f : 1.8f);
    const float airDb  = air * (rage ? 5.0f : 4.0f);
    setCoeffs (presence, Coeffs::makePeakFilter (sr, 3500.0f, 0.8f,
                  juce::Decibels::decibelsToGain (presDb)));
    setCoeffs (airShelf, Coeffs::makeHighShelf (sr, 11000.0f, 0.7f,
                  juce::Decibels::decibelsToGain (airDb)));
}

void VocalAutoMixProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sampleRateHz = sampleRate;
    const auto channels = (juce::uint32) juce::jmax (1, getTotalNumOutputChannels());
    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) samplesPerBlock, channels };

    // Koeffizienten zuerst setzen, dann prepare
    updateEq (0.6f, 0.4f, false, true);
    setCoeffs (deEssHP, Coeffs::makeHighPass (sampleRate, 6500.0f));

    for (auto* f : { &highPass, &mudCut, &boxCut, &presence, &airShelf, &deEssHP })
    {
        f->prepare (spec);
        f->reset();
    }

    comp1.prepare (spec);
    comp2.prepare (spec);
    limiter.prepare (spec);
    inGain.prepare (spec);
    outGain.prepare (spec);
    inGain.setRampDurationSeconds (0.05);
    outGain.setRampDurationSeconds (0.05);

    limiter.setThreshold (-1.0f);
    limiter.setRelease (60.0f);

    sibBuffer.setSize ((int) channels, samplesPerBlock);
    deEssEnv = 0.0f;
}

void VocalAutoMixProcessor::runDeEsser (juce::AudioBuffer<float>& buffer, float amount)
{
    if (amount < 0.01f) return;

    const int n  = buffer.getNumSamples();
    const int ch = buffer.getNumChannels();

    sibBuffer.setSize (ch, n, false, false, true);
    for (int c = 0; c < ch; ++c)
        sibBuffer.copyFrom (c, 0, buffer, c, 0, n);

    juce::dsp::AudioBlock<float> sibBlock (sibBuffer);
    juce::dsp::ProcessContextReplacing<float> sibCtx (sibBlock);
    deEssHP.process (sibCtx);   // sibBuffer = nur die hohen S-Laute

    const float thresholdDb = -20.0f - 20.0f * amount;
    const float ratio = 4.0f;
    const float atk = std::exp (-1.0f / (0.0005f * (float) sampleRateHz));
    const float rel = std::exp (-1.0f / (0.040f  * (float) sampleRateHz));

    for (int i = 0; i < n; ++i)
    {
        float level = 0.0f;
        for (int c = 0; c < ch; ++c)
            level = juce::jmax (level, std::abs (sibBuffer.getReadPointer (c)[i]));

        const float coef = level > deEssEnv ? atk : rel;
        deEssEnv = coef * deEssEnv + (1.0f - coef) * level;

        const float levelDb = juce::Decibels::gainToDecibels (deEssEnv + 1.0e-9f);
        const float over = levelDb - thresholdDb;
        const float gr = over > 0.0f ? over * (1.0f - 1.0f / ratio) : 0.0f;
        const float g = juce::Decibels::decibelsToGain (-gr);

        for (int c = 0; c < ch; ++c)
            buffer.getWritePointer (c)[i] -= sibBuffer.getReadPointer (c)[i] * (1.0f - g);
    }
}

void VocalAutoMixProcessor::runSaturation (juce::AudioBuffer<float>& buffer, float amount)
{
    if (amount < 0.01f) return;
    const float drive = 1.0f + 3.0f * amount;
    const float mix = amount;

    for (int c = 0; c < buffer.getNumChannels(); ++c)
    {
        auto* d = buffer.getWritePointer (c);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const float x = d[i];
            const float wet = std::tanh (x * drive) / drive;
            d[i] = x + mix * (wet - x);
        }
    }
}

void VocalAutoMixProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    for (int i = getTotalNumInputChannels(); i < getTotalNumOutputChannels(); ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };

    const bool  rage  = get ("mode") > 0.5f;
    const float clean = get ("clean") / 100.0f;
    const float compA = get ("comp")  / 100.0f;
    const float deess = get ("deess") / 100.0f;
    const float sat   = get ("sat")   / 100.0f;
    const float air   = get ("air")   / 100.0f;

    updateEq (clean, air, rage, false);

    // Kompressor 1: gleichmaessige Lautstaerke
    const float thr1 = -10.0f - 20.0f * compA;
    const float r1   = 1.0f + (rage ? 5.0f : 4.0f) * compA;
    comp1.setThreshold (thr1);
    comp1.setRatio (r1);
    comp1.setAttack (rage ? 8.0f : 15.0f);
    comp1.setRelease (120.0f);

    // Kompressor 2: schnell, faengt Spitzen
    const float thr2 = -6.0f - 12.0f * compA;
    const float r2   = 1.0f + 5.0f * compA;
    comp2.setThreshold (thr2);
    comp2.setRatio (r2);
    comp2.setAttack (1.0f);
    comp2.setRelease (60.0f);

    const float makeup = -thr1 * (1.0f - 1.0f / r1) * 0.35f
                         - thr2 * (1.0f - 1.0f / r2) * 0.15f;

    inGain.setGainDecibels (get ("in"));
    outGain.setGainDecibels (get ("out") + makeup);

    juce::dsp::AudioBlock<float> block (buffer);
    juce::dsp::ProcessContextReplacing<float> ctx (block);

    inGain.process (ctx);
    highPass.process (ctx);
    mudCut.process (ctx);
    boxCut.process (ctx);
    comp1.process (ctx);
    comp2.process (ctx);
    runDeEsser (buffer, deess);
    runSaturation (buffer, sat * (rage ? 1.2f : 1.0f) > 1.0f ? 1.0f : sat * (rage ? 1.2f : 1.0f));
    presence.process (ctx);
    airShelf.process (ctx);
    outGain.process (ctx);
    limiter.process (ctx);
}

juce::AudioProcessorEditor* VocalAutoMixProcessor::createEditor()
{
    return new VocalAutoMixEditor (*this);
}

void VocalAutoMixProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void VocalAutoMixProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VocalAutoMixProcessor();
}
