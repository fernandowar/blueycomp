#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout DarkLimiterAudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // Threshold (entrada): bajarlo sube la ganancia que entra al limitador
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "threshold", 1 }, "Threshold",
        juce::NormalisableRange<float> (-20.0f, 0.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    // Output = techo (ceiling)
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "ceiling", 1 }, "Output",
        juce::NormalisableRange<float> (-12.0f, 0.0f, 0.1f), -0.2f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "truepeak", 1 }, "True Peak", true));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "bypass", 1 }, "Bypass", false));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "unlink", 1 }, "Unlink", false));

    // Carácter del release: 1 Transparente, 2 Punch, 3 Suave (el lookahead es el mismo en los tres)
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "mode", 1 }, "Modo", juce::StringArray { "Transparente", "Punch", "Suave" }, 0));

    return layout;
}

DarkLimiterAudioProcessor::DarkLimiterAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    thresholdParam = apvts.getRawParameterValue ("threshold");
    ceilingParam   = apvts.getRawParameterValue ("ceiling");
    truePeakParam  = apvts.getRawParameterValue ("truepeak");
    bypassParam    = apvts.getRawParameterValue ("bypass");
    unlinkParam    = apvts.getRawParameterValue ("unlink");
    modeParam      = apvts.getRawParameterValue ("mode");
}

bool DarkLimiterAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& in  = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void DarkLimiterAudioProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr;

    // Etapa 1: lookahead 3 ms (ataque 10-90% de ~1.7 ms) + release de dos constantes de tiempo: rápido
    //          (3 ms, ~90% recuperado en 12 ms) y cola lenta (30 ms, hasta ~70 ms), medido contra una
    //          referencia de ataque/release. Sin saturación. Por debajo de ~140 Hz la ganancia recupera más lento.
    // Etapa 2: lookahead 1.5 ms, release 60 ms: red de seguridad (True Peak) que casi no actúa.
    stage1.prepare (sr, 3.0f, 3.0f, 30.0f, 0.10f);   // el release real lo fija applyMode
    appliedMode = -1;
    applyMode (juce::roundToInt (modeParam->load()));
    stage2.prepare (sr, 1.5f, 60.0f, 60.0f);
    lufs.prepare (sr);

    latencySamples = stage1.latency() + stage2.latency();
    setLatencySamples (latencySamples);

    dryLen = latencySamples + 2;
    for (auto& r : dryRing) r.assign ((size_t) dryLen, 0.0f);
    dryPos = 0;

    inGain.reset (sr, 0.02);
    inGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (-thresholdParam->load()));
    ceilGain.reset (sr, 0.02);
    ceilGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (ceilingParam->load()));
    wetMix.reset (sr, 0.02);
    wetMix.setCurrentAndTargetValue (bypassParam->load() > 0.5f ? 0.0f : 1.0f);
}

void DarkLimiterAudioProcessor::applyMode (int mode)
{
    mode = juce::jlimit (0, 2, mode);
    if (mode == appliedMode) return;
    appliedMode = mode;
    switch (mode)
    {
        // Transparente: release casi instantáneo y proporcional a la profundidad (medido contra Ozone IRC II):
        //   tau = 0.15 ms por dB de reducción (mínimo 0.25 ms, máximo 4 ms) + cola lenta de 25 ms al 4 %
        case 0:  stage1.setDepthRelease (0.15f, 0.25f, 4.0f, 25.0f, 0.04f); stage1.setLowBandSlow (140.0f, 140.0f); break;
        // Punch: aún más rápido, graves con recuperación lenta (200 ms) para conservar la pegada del bombo
        case 1:  stage1.setDepthRelease (0.08f, 0.10f, 4.0f, 25.0f, 0.06f); stage1.setLowBandSlow (140.0f, 200.0f); break;
        // Suave: el Transparente de la v1.3 (release de 3 ms + cola de 30 ms)
        default: stage1.setTimes (3.0f, 30.0f, 0.10f);                       stage1.setLowBandSlow (140.0f, 60.0f); break;
    }
}

void DarkLimiterAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numCh = juce::jmin (buffer.getNumChannels(), 2);
    const int numSamples = buffer.getNumSamples();
    if (numCh == 0 || numSamples == 0) return;

    inGain.setTargetValue (juce::Decibels::decibelsToGain (-thresholdParam->load()));
    ceilGain.setTargetValue (juce::Decibels::decibelsToGain (ceilingParam->load()));
    wetMix.setTargetValue (bypassParam->load() > 0.5f ? 0.0f : 1.0f);
    const bool truePeak = truePeakParam->load() > 0.5f;

    const bool unlink = unlinkParam->load() > 0.5f;
    applyMode (juce::roundToInt (modeParam->load()));

    float* chL = buffer.getWritePointer (0);
    float* chR = numCh > 1 ? buffer.getWritePointer (1) : nullptr;

    float maxGr = 0.0f, maxPeak = 0.0f;

    for (int start = 0; start < numSamples; start += kChunk)
    {
        const int n = juce::jmin (kChunk, numSamples - start);

        for (int i = 0; i < n; ++i)
        {
            const float g = inGain.getNextValue();
            const float c = ceilGain.getNextValue();
            const float m = wetMix.getNextValue();

            const float dryL = chL[start + i];
            const float dryR = chR != nullptr ? chR[start + i] : dryL;

            const float s[2] = { dryL, dryR };

            // copia seca retrasada por la latencia total
            const int rp = (dryPos + dryLen - latencySamples) % dryLen;
            const float dl = dryRing[0][(size_t) rp];
            const float dr = dryRing[1][(size_t) rp];
            dryRing[0][(size_t) dryPos] = dryL;
            dryRing[1][(size_t) dryPos] = dryR;
            dryPos = (dryPos + 1) % dryLen;

            // limitador de dos etapas
            float a, b, wl, wr;
            stage1.process (s[0] * g, s[1] * g, c, truePeak, unlink, a, b);
            stage2.process (a, b, c, truePeak, unlink, wl, wr);

            // seguro final: nunca por encima del techo
            wl = juce::jlimit (-c, c, wl);
            wr = juce::jlimit (-c, c, wr);

            const float grLin = stage1.currentGain() * stage2.currentGain();
            maxGr = juce::jmax (maxGr, -juce::Decibels::gainToDecibels (grLin, -60.0f));

            const float outL = dl + m * (wl - dl);
            const float outR = dr + m * (wr - dr);
            chL[start + i] = outL;
            if (chR != nullptr) chR[start + i] = outR;

            maxPeak = juce::jmax (maxPeak, std::abs (outL), std::abs (outR));
            lufs.process (outL, outR);
        }
    }

    gainReductionDb.store (wetMix.getCurrentValue() > 0.5f ? maxGr : 0.0f);
    outputPeakDb.store (juce::Decibels::gainToDecibels (maxPeak, -100.0f));
    lufsShortTerm.store (lufs.value());
}

juce::AudioProcessorEditor* DarkLimiterAudioProcessor::createEditor()
{
    return new DarkLimiterAudioProcessorEditor (*this);
}

void DarkLimiterAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void DarkLimiterAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DarkLimiterAudioProcessor();
}
